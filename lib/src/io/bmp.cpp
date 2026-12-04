// BMP okuma-yazma — tamamen elle yazıldı.
//
// Dosya yapısı: 14 baytlık dosya başlığı ("BM", boyut, veri ofseti)
//             + en az 40 baytlık bilgi başlığı (genişlik, yükseklik, bit derinliği, sıkıştırma)
//             + (8 bit için) renk paleti + piksel verisi.
// Dikkat: satırlar normalde ALTTAN ÜSTE saklanır, her satır 4 bayta hizalanır (dolgu),
// renk sırası BGR'dir. Başlık alan alan (little-endian) okunur; struct paketlemeye güvenilmez.
#include "codecs.hpp"

#include <imglib/io.hpp>

#include <array>
#include <limits>
#include <string>

namespace imglib::detail {
namespace {

constexpr std::uint32_t kBiRgb = 0;       // sıkıştırmasız
constexpr std::uint32_t kBiBitfields = 3; // renk maskeli (32 bit)

std::uint16_t read16(std::span<const std::uint8_t> b, std::size_t off) {
    if (off + 2 > b.size()) throw IOError("BMP: dosya kesik");
    return static_cast<std::uint16_t>(b[off] | (b[off + 1] << 8));
}

std::uint32_t read32(std::span<const std::uint8_t> b, std::size_t off) {
    if (off + 4 > b.size()) throw IOError("BMP: dosya kesik");
    return static_cast<std::uint32_t>(b[off]) | (static_cast<std::uint32_t>(b[off + 1]) << 8) |
           (static_cast<std::uint32_t>(b[off + 2]) << 16) | (static_cast<std::uint32_t>(b[off + 3]) << 24);
}

std::int32_t read32s(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::int32_t>(read32(b, off));
}

void put16(std::vector<std::uint8_t>& v, std::uint16_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}

void put32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<std::uint8_t>((x >> (8 * i)) & 0xFF));
}

// Bir satırın bayt cinsinden uzunluğu (4 bayta yukarı yuvarlanmış).
std::size_t rowStride(int bitsPerPixel, int width) {
    return ((static_cast<std::size_t>(bitsPerPixel) * static_cast<std::size_t>(width) + 31) / 32) * 4;
}

// Piksel verisi başlıktaki boyuta yetiyor mu? Bellek ayırmadan önce, stb_image'a bırakılan türlerde de
// (1, 4, 16 bit, OS/2 başlığı, başka maskeler) bakılır: stb görüntünün belleğini veriye bakmadan ayırır, eksik
// veriyi sıfırla doldurur. Yoksa 42 baytlık bir dosya 13000×13000'lik siyah bir görüntüye "çözülürdü"
// (bozuk dosya taraması: 1,4 GB bellek, 10 s).
void requirePixelData(std::span<const std::uint8_t> b, std::uint32_t dataOffset, int bpp, int width, int height) {
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32)
        throw IOError("BMP: desteklenmeyen bit derinliği (" + std::to_string(bpp) + ")");
    if (dataOffset > b.size() ||
        rowStride(bpp, width) * static_cast<std::size_t>(height) > b.size() - dataOffset)
        throw IOError("BMP: dosya kesik (piksel verisi eksik)");
}

} // namespace

bool looksLikeBMP(std::span<const std::uint8_t> b) noexcept {
    return b.size() >= 2 && b[0] == 'B' && b[1] == 'M';
}

std::optional<Image> decodeBMP(std::span<const std::uint8_t> b) {
    if (!looksLikeBMP(b)) throw IOError("BMP: geçersiz başlık");
    const std::uint32_t dataOffset = read32(b, 10);
    const std::uint32_t dibSize = read32(b, 14);
    if (dibSize < 40) {
        // Eski OS/2 başlığı (12 bayt, 16 bitlik boyutlar) → stb_image; önce veri yetiyor mu?
        if (dibSize == 12) requirePixelData(b, dataOffset, read16(b, 24), read16(b, 18), read16(b, 20));
        return std::nullopt;
    }

    const std::int32_t width = read32s(b, 18);
    const std::int32_t rawHeight = read32s(b, 22);
    const std::uint16_t planes = read16(b, 26);
    const std::uint16_t bpp = read16(b, 28);
    const std::uint32_t compression = read32(b, 30);
    const std::uint32_t colorsUsed = read32(b, 46);

    if (planes != 1) throw IOError("BMP: geçersiz düzlem sayısı");
    if (width <= 0 || width > kMaxDimension || rawHeight == 0 ||
        rawHeight == std::numeric_limits<std::int32_t>::min())
        throw IOError("BMP: geçersiz boyut");
    const bool topDown = rawHeight < 0; // negatif yükseklik: satırlar üstten alta
    const int height = topDown ? -rawHeight : rawHeight;
    if (height > kMaxDimension) throw IOError("BMP: geçersiz boyut");

    if (compression != kBiRgb && compression != kBiBitfields) return std::nullopt; // RLE vb.: stb reddeder
    requirePixelData(b, dataOffset, bpp, width, height); // stb'ye gidecek olsa da
    if (bpp != 8 && bpp != 24 && bpp != 32) return std::nullopt; // 1, 4, 16 bit → stb_image
    if (compression == kBiBitfields) {
        if (bpp != 32) return std::nullopt;
        // Standart BGRA maskeleri dışındakileri stb_image'a bırak. Maskeler 54. bayttan başlar.
        if (read32(b, 54) != 0x00FF0000u || read32(b, 58) != 0x0000FF00u || read32(b, 62) != 0x000000FFu)
            return std::nullopt;
    }

    const std::size_t stride = rowStride(bpp, width);

    // 8 bit: palet (BGRA girdileri). Palet griyse tek kanallı görüntü üretilir.
    std::vector<std::array<std::uint8_t, 3>> palette;
    bool grayPalette = true;
    if (bpp == 8) {
        const std::uint32_t n = colorsUsed != 0 ? colorsUsed : 256u;
        if (n > 256) throw IOError("BMP: geçersiz palet");
        const std::size_t paletteOffset = 14 + static_cast<std::size_t>(dibSize);
        if (paletteOffset + static_cast<std::size_t>(n) * 4 > dataOffset) throw IOError("BMP: palet bozuk");
        palette.resize(n);
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::size_t o = paletteOffset + static_cast<std::size_t>(i) * 4;
            palette[i] = {b[o + 2], b[o + 1], b[o]};
            if (palette[i][0] != palette[i][1] || palette[i][1] != palette[i][2]) grayPalette = false;
        }
    }

    const int channels = (bpp == 8 && grayPalette) ? 1 : 3;
    Image img(width, height, channels);
    const std::size_t bytesPerPixel = bpp / 8;

    for (int y = 0; y < height; ++y) {
        const int srcRow = topDown ? y : height - 1 - y;
        const std::uint8_t* src = b.data() + dataOffset + static_cast<std::size_t>(srcRow) * stride;
        std::uint8_t* dst = img.row(y);
        for (int x = 0; x < width; ++x) {
            const auto xi = static_cast<std::size_t>(x);
            if (bpp == 8) {
                const std::uint8_t idx = src[xi];
                if (idx >= palette.size()) throw IOError("BMP: palet dışı renk indeksi");
                if (channels == 1) {
                    dst[xi] = palette[idx][0];
                } else {
                    dst[3 * xi] = palette[idx][0];
                    dst[3 * xi + 1] = palette[idx][1];
                    dst[3 * xi + 2] = palette[idx][2];
                }
            } else {
                const std::uint8_t* p = src + xi * bytesPerPixel; // BGR(A) → RGB
                dst[3 * xi] = p[2];
                dst[3 * xi + 1] = p[1];
                dst[3 * xi + 2] = p[0];
            }
        }
    }
    return img;
}

std::vector<std::uint8_t> encodeBMP(const Image& img) {
    requireNonEmpty(img, "encodeBMP");
    // 1-2 kanal → 8 bit gri paletli, 3-4 kanal → 24 bit (alfa yazılmaz)
    const bool gray = img.channels() < 3;
    const int bpp = gray ? 8 : 24;
    const std::size_t stride = rowStride(bpp, img.width());
    const std::uint32_t paletteBytes = gray ? 256u * 4u : 0u;
    const std::uint32_t dataOffset = 14u + 40u + paletteBytes;
    const std::size_t imageBytes = stride * static_cast<std::size_t>(img.height());
    const std::size_t fileSize = dataOffset + imageBytes;
    if (fileSize > std::numeric_limits<std::uint32_t>::max()) throw IOError("BMP: görüntü çok büyük");

    std::vector<std::uint8_t> out;
    out.reserve(fileSize);

    // Dosya başlığı (14 bayt)
    out.push_back('B');
    out.push_back('M');
    put32(out, static_cast<std::uint32_t>(fileSize));
    put16(out, 0);
    put16(out, 0);
    put32(out, dataOffset);

    // Bilgi başlığı — BITMAPINFOHEADER (40 bayt)
    put32(out, 40);
    put32(out, static_cast<std::uint32_t>(img.width()));
    put32(out, static_cast<std::uint32_t>(img.height())); // pozitif → satırlar alttan üste
    put16(out, 1);
    put16(out, static_cast<std::uint16_t>(bpp));
    put32(out, kBiRgb);
    put32(out, static_cast<std::uint32_t>(imageBytes));
    put32(out, 2835); // 72 DPI (metre başına piksel)
    put32(out, 2835);
    put32(out, gray ? 256u : 0u);
    put32(out, 0);

    if (gray) {
        for (int i = 0; i < 256; ++i) {
            const auto v = static_cast<std::uint8_t>(i);
            out.push_back(v);
            out.push_back(v);
            out.push_back(v);
            out.push_back(0);
        }
    }

    const int ch = img.channels();
    for (int y = img.height() - 1; y >= 0; --y) {
        const std::uint8_t* row = img.row(y);
        const std::size_t start = out.size();
        for (int x = 0; x < img.width(); ++x) {
            const std::uint8_t* p = row + static_cast<std::size_t>(x) * static_cast<std::size_t>(ch);
            if (gray) {
                out.push_back(p[0]);
            } else {
                out.push_back(p[2]);
                out.push_back(p[1]);
                out.push_back(p[0]);
            }
        }
        while (out.size() - start < stride) out.push_back(0); // satır dolgusu
    }
    return out;
}

} // namespace imglib::detail
