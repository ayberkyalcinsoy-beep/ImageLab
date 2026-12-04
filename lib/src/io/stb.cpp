// stb_image / stb_image_write köprüsü: PNG, JPEG (ve bizim çözmediğimiz BMP türleri) çözme; PNG ve JPEG yazma.
// Dosya API'leri kapalı (STBI_NO_STDIO): her şey bellek üzerinden. Böylece dosya açma işi
// std::filesystem::path ile bizde kalır ve Türkçe karakterli yollar sorun çıkarmaz.
//
// Yalnızca bu biçimler derlenir (STBI_ONLY_*). TGA'nın imzası yoktur: açık kalsaydı bozuk herhangi bir dosya
// TGA sanılıp dev bir görüntüye "çözülebilirdi" (bozuk dosya taramasında 49 bayttan 13621×12320 piksel).
// Çözmeye başlamadan başlığa bakılır: boyut bizim sınırlarımıza sığmalı, dosyadaki veri de o boyuta yetmeli.
// stb ikisine de güvenir: belleği veriden önce ayırır, eksik veriyi sıfırla (JPEG'de griyle) doldurur.
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "codecs.hpp"

#include <imglib/io.hpp>

#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <memory>
#include <string>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#define STBI_NO_STDIO
#define STBI_FAILURE_USERMSG
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP // 1, 4 ve 16 bit, OS/2 başlıklı, standart dışı maskeli BMP'ler (bmp.cpp'nin bıraktıkları)
#define STBI_MAX_DIMENSIONS (1 << 15)
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace imglib::detail {
namespace {

static_assert(STBI_MAX_DIMENSIONS == kMaxDimension, "stb'nin boyut sınırı imglib'inkiyle aynı olmalı");

// stb_image_write çıktısını std::vector'e ekleyen geri çağırma fonksiyonu.
void appendBytes(void* context, void* data, int size) {
    auto* out = static_cast<std::vector<std::uint8_t>*>(context);
    const auto* p = static_cast<const std::uint8_t*>(data);
    out->insert(out->end(), p, p + size);
}

// Deflate en çok 1032 kat açar: 258 baytlık bir kopya en az 2 bit tutar (uzunluk ve uzaklık kodu, birer bit).
constexpr std::uint64_t kDeflateMaxRatio = 1032;
// JPEG'de tam çözünürlüklü kanalın her 8×8 bloğu en az 1 bit tutar (DC kodu): w·h/512 bayttan küçük bir JPEG
// eksiksiz olamaz. İki kat pay bırakılır: kesik ama işe yarar dosyalar yine açılır.
constexpr std::uint64_t kJpegMaxPixelsPerByte = 1024;

bool looksLikePNG(std::span<const std::uint8_t> b) {
    static constexpr std::array<std::uint8_t, 8> kSignature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    return b.size() >= kSignature.size() && std::equal(kSignature.begin(), kSignature.end(), b.begin());
}

bool looksLikeJPEG(std::span<const std::uint8_t> b) { return b.size() >= 2 && b[0] == 0xFF && b[1] == 0xD8; }

std::uint32_t readBE32(std::span<const std::uint8_t> b, std::size_t at) {
    return (std::uint32_t{b[at]} << 24) | (std::uint32_t{b[at + 1]} << 16) | (std::uint32_t{b[at + 2]} << 8) |
           std::uint32_t{b[at + 3]};
}

constexpr std::uint32_t chunkType(const char (&name)[5]) {
    std::uint32_t type = 0;
    for (int i = 0; i < 4; ++i) type = (type << 8) | static_cast<std::uint8_t>(name[i]);
    return type;
}

std::string sizeText(int w, int h) { return std::to_string(w) + "×" + std::to_string(h); }

// PNG parçalarını (chunk) stb'den önce dolaşır, stb'nin yaptığı gibi: uzunluk, tür, veri, CRC; IEND'de durur.
// stb, IDAT'ın uzunluk alanı kadar belleği veriyi okumadan ayırır (bozuk dosya taramasında 180 baytlık bir
// dosya 931 MB), açılmış veri için de başlıktaki boyut kadar yer açar. w ve h stbi_info'dan, sınırlar içinde.
void requireEnoughPngData(std::span<const std::uint8_t> b, int w, int h) {
    std::uint64_t pixelBytes = 0; // başlıktaki görüntünün açılmış verisi en az bu kadar (filtre baytları hariç)
    std::uint64_t compressed = 0; // IDAT'ların toplamı
    bool seenHeader = false;
    std::size_t pos = 8;
    while (pos + 8 <= b.size()) {
        const std::uint32_t length = readBE32(b, pos);
        const std::uint32_t type = readBE32(b, pos + 4);
        if (type == chunkType("IEND")) break; // stb burada biter, uzunluğuna bakmaz
        const std::size_t available = b.size() - pos - 8;
        if (type == chunkType("IDAT")) {
            if (length > available) throw IOError("PNG: dosya kesik (IDAT parçası dosyanın sonunu aşıyor)");
            compressed += length;
        } else if (type == chunkType("IHDR") && !seenHeader && length == 13 && available >= 13) {
            seenHeader = true;
            const unsigned depth = b[pos + 16];
            const unsigned colorType = b[pos + 17];
            const unsigned samples = colorType == 2 ? 3 : colorType == 4 ? 2 : colorType == 6 ? 4 : 1; // 0, 3: 1
            pixelBytes = static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) * samples * depth / 8;
        }
        if (length > available) break; // dosyanın sonunu aşan parça: stb de ötesini okuyamaz, hata verir
        pos += 12 + static_cast<std::size_t>(length);
    }
    if (pixelBytes > compressed * kDeflateMaxRatio + 4096)
        throw IOError("PNG: dosya kesik (sıkıştırılmış veri " + sizeText(w, h) + " piksele yetmez)");
}

// stb eksik JPEG verisini griyle doldurur: 766 baytlık bozuk bir dosya 13000×13000'lik gri bir görüntüye
// "çözülürdü" (bozuk dosya taraması: 1,4 GB bellek, 11 s).
void requireEnoughJpegData(std::size_t size, int w, int h) {
    if (static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) > size * kJpegMaxPixelsPerByte)
        throw IOError("JPEG: dosya kesik (" + std::to_string(size) + " bayt " + sizeText(w, h) + " piksele yetmez)");
}

} // namespace

Image flattenAlpha(const std::uint8_t* data, int width, int height, int channels) {
    const bool hasAlpha = (channels == 2 || channels == 4);
    const int outChannels = channels <= 2 ? 1 : 3;
    Image img(width, height, outChannels);
    std::uint8_t* dst = img.data();
    const std::size_t count = img.pixelCount();
    const auto inCh = static_cast<std::size_t>(channels);
    const auto outCh = static_cast<std::size_t>(outChannels);
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint8_t* p = data + i * inCh;
        const int a = hasAlpha ? p[inCh - 1] : 255;
        for (std::size_t c = 0; c < outCh; ++c) {
            // sonuç = renk·α + beyaz·(1-α)
            dst[i * outCh + c] = static_cast<std::uint8_t>((p[c] * a + 255 * (255 - a) + 127) / 255);
        }
    }
    return img;
}

Image decodeWithStb(std::span<const std::uint8_t> bytes) {
    if (bytes.empty()) throw IOError("Görüntü çözülemedi: veri boş");
    if (bytes.size() > static_cast<std::size_t>(INT_MAX)) throw IOError("Görüntü çözülemedi: dosya çok büyük");

    const auto fail = [] {
        const char* why = stbi_failure_reason();
        return IOError(std::string("Görüntü çözülemedi: ") + (why != nullptr ? why : "bilinmeyen biçim"));
    };
    const int size = static_cast<int>(bytes.size());
    int w = 0;
    int h = 0;
    int n = 0;
    // Önce yalnızca başlık: boyut, flattenAlpha'nın üreteceği görüntünün sınırlarına sığıyor mu? Başlık
    // okunamazsa karar stbi_load'a kalır: aynı başlık aşamasında durur ve asıl nedeni söyler (stbi_info
    // bütün biçimleri denediği için hep "bilinmeyen biçim" derdi; ör. 2^30 baytı aşan PNG için).
    if (stbi_info_from_memory(bytes.data(), size, &w, &h, &n) != 0) {
        const std::size_t outChannels = n <= 2 ? 1 : 3;
        if (w <= 0 || h <= 0 || w > kMaxDimension || h > kMaxDimension ||
            static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * outChannels > kMaxElements)
            throw IOError("Görüntü boyutu desteklenmiyor: " + sizeText(w, h) + " (kenar en çok " +
                          std::to_string(kMaxDimension) + " piksel, toplam en çok " +
                          std::to_string(kMaxElements / 1'000'000) + " milyon değer)");
        // Boyut sınırlara sığsa da dosyadaki veri o boyuta yetmeli (BMP için bu bakış bmp.cpp'de).
        if (looksLikePNG(bytes)) requireEnoughPngData(bytes, w, h);
        else if (looksLikeJPEG(bytes)) requireEnoughJpegData(bytes.size(), w, h);
    }

    // RAII: stb'nin ayırdığı bellek, unique_ptr yok olurken stbi_image_free ile serbest bırakılır.
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(), size, &w, &h, &n, 0), &stbi_image_free);
    if (!pixels) throw fail();
    if (w <= 0 || h <= 0 || w > kMaxDimension || h > kMaxDimension) throw IOError("Görüntü boyutu desteklenmiyor");
    return flattenAlpha(pixels.get(), w, h, n);
}

std::vector<std::uint8_t> encodePNG(const Image& img) {
    requireNonEmpty(img, "encodePNG");
    std::vector<std::uint8_t> out;
    if (stbi_write_png_to_func(appendBytes, &out, img.width(), img.height(), img.channels(), img.data(),
                               static_cast<int>(img.rowSize())) == 0)
        throw IOError("PNG kodlanamadı");
    return out;
}

std::vector<std::uint8_t> encodeJPEG(const Image& img, int quality) {
    requireNonEmpty(img, "encodeJPEG");
    std::vector<std::uint8_t> out;
    if (stbi_write_jpg_to_func(appendBytes, &out, img.width(), img.height(), img.channels(), img.data(),
                               std::clamp(quality, 1, 100)) == 0)
        throw IOError("JPEG kodlanamadı");
    return out;
}

} // namespace imglib::detail
