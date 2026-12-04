// stb_image / stb_image_write köprüsü: PNG, JPEG (ve TGA, GIF, ...) çözme; PNG ve JPEG yazma.
// Dosya API'leri kapalı (STBI_NO_STDIO): her şey bellek üzerinden. Böylece dosya açma işi
// std::filesystem::path ile bizde kalır ve Türkçe karakterli yollar sorun çıkarmaz.
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "codecs.hpp"

#include <imglib/io.hpp>

#include <algorithm>
#include <climits>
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

// stb_image_write çıktısını std::vector'e ekleyen geri çağırma fonksiyonu.
void appendBytes(void* context, void* data, int size) {
    auto* out = static_cast<std::vector<std::uint8_t>*>(context);
    const auto* p = static_cast<const std::uint8_t*>(data);
    out->insert(out->end(), p, p + size);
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

    int w = 0;
    int h = 0;
    int n = 0;
    // RAII: stb'nin ayırdığı bellek, unique_ptr yok olurken stbi_image_free ile serbest bırakılır.
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &n, 0), &stbi_image_free);
    if (!pixels) {
        const char* why = stbi_failure_reason();
        throw IOError(std::string("Görüntü çözülemedi: ") + (why != nullptr ? why : "bilinmeyen biçim"));
    }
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
