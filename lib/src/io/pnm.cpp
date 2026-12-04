// PNM (PGM / PPM) okuma-yazma — tamamen elle yazıldı.
//
// Başlık: "P5" veya "P6" (ikili) / "P2" veya "P3" (metin), ardından genişlik, yükseklik,
// en büyük değer (maxval). Başlıkta '#' ile başlayan yorum satırları olabilir.
#include "codecs.hpp"

#include <imglib/io.hpp>

#include <string>

namespace imglib::detail {
namespace {

constexpr bool isSpace(std::uint8_t c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}
constexpr bool isDigit(std::uint8_t c) noexcept { return c >= '0' && c <= '9'; }

// Başlıktaki sayıları ve metin (P2/P3) piksel değerlerini okuyan küçük ayrıştırıcı.
class PnmParser {
public:
    explicit PnmParser(std::span<const std::uint8_t> bytes) noexcept : b_(bytes) {}

    void skipSpacesAndComments() noexcept {
        while (pos_ < b_.size()) {
            if (b_[pos_] == '#') {
                while (pos_ < b_.size() && b_[pos_] != '\n' && b_[pos_] != '\r') ++pos_;
            } else if (isSpace(b_[pos_])) {
                ++pos_;
            } else {
                break;
            }
        }
    }

    int readInt(const char* what) {
        skipSpacesAndComments();
        if (pos_ >= b_.size() || !isDigit(b_[pos_])) throw IOError(std::string("PNM: ") + what + " okunamadı");
        long long v = 0;
        while (pos_ < b_.size() && isDigit(b_[pos_])) {
            v = v * 10 + (b_[pos_] - '0');
            if (v > 1'000'000) throw IOError(std::string("PNM: ") + what + " çok büyük");
            ++pos_;
        }
        return static_cast<int>(v);
    }

    // İkili verinin başlıktan tek bir boşluk karakteriyle ayrılması gerekir.
    void skipSingleWhitespace() {
        if (pos_ >= b_.size() || !isSpace(b_[pos_])) throw IOError("PNM: başlık bozuk");
        ++pos_;
    }

    [[nodiscard]] std::size_t position() const noexcept { return pos_; }
    [[nodiscard]] std::size_t remaining() const noexcept { return b_.size() - pos_; }
    [[nodiscard]] std::uint8_t byteAt(std::size_t i) const noexcept { return b_[i]; }

private:
    std::span<const std::uint8_t> b_;
    std::size_t pos_ = 0;
};

} // namespace

bool looksLikePNM(std::span<const std::uint8_t> b) noexcept {
    return b.size() >= 2 && b[0] == 'P' && (b[1] == '2' || b[1] == '3' || b[1] == '5' || b[1] == '6');
}

Image decodePNM(std::span<const std::uint8_t> b) {
    if (!looksLikePNM(b)) throw IOError("PNM: desteklenmeyen tür (yalnızca P2, P3, P5, P6)");
    const auto kind = static_cast<char>(b[1]);
    const bool binary = (kind == '5' || kind == '6');
    const int channels = (kind == '3' || kind == '6') ? 3 : 1;

    PnmParser p(b.subspan(2));
    const int w = p.readInt("genişlik");
    const int h = p.readInt("yükseklik");
    const int maxval = p.readInt("en büyük değer");
    if (w <= 0 || h <= 0 || w > kMaxDimension || h > kMaxDimension) throw IOError("PNM: geçersiz boyut");
    if (maxval <= 0 || maxval > 255) throw IOError("PNM: yalnızca 8 bit (maxval ≤ 255) desteklenir");

    // maxval < 255 ise değerler 0-255 aralığına ölçeklenir.
    auto scale = [maxval](int v) -> std::uint8_t {
        if (v > maxval) v = maxval;
        if (maxval == 255) return static_cast<std::uint8_t>(v);
        return static_cast<std::uint8_t>((v * 255 + maxval / 2) / maxval);
    };

    // Veri yetmiyorsa bellek ayırmadan reddet: 19 baytlık "P6 13000 13000 255" başlığı yarım GB istemesin.
    // İkili: değer başına bir bayt. Metin: değer başına en az bir rakam ve araya birer ayırıcı.
    const std::size_t count =
        static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * static_cast<std::size_t>(channels);
    if (binary) p.skipSingleWhitespace();
    if (p.remaining() < (binary ? count : 2 * count - 1)) throw IOError("PNM: dosya kesik (piksel verisi eksik)");

    Image img(w, h, channels);
    std::uint8_t* dst = img.data();

    if (binary) {
        const std::size_t start = p.position();
        for (std::size_t i = 0; i < count; ++i) dst[i] = scale(p.byteAt(start + i));
    } else {
        for (std::size_t i = 0; i < count; ++i) dst[i] = scale(p.readInt("piksel değeri"));
    }
    return img;
}

std::vector<std::uint8_t> encodePNM(const Image& img, PnmKind kind) {
    requireNonEmpty(img, "encodePNM");
    // P5 (gri) ya da P6 (RGB); alfa yazılmaz. Auto'da tür kanal sayısından gelir.
    const int ch = img.channels();
    const bool color = kind == PnmKind::Color || (kind == PnmKind::Auto && ch >= 3);
    const int outChannels = color ? 3 : 1;
    const std::string header = std::string(color ? "P6" : "P5") + "\n# imglib\n" + std::to_string(img.width()) +
                               " " + std::to_string(img.height()) + "\n255\n";

    std::vector<std::uint8_t> out(header.begin(), header.end());
    out.reserve(out.size() + img.pixelCount() * static_cast<std::size_t>(outChannels));
    for (int y = 0; y < img.height(); ++y) {
        const std::uint8_t* row = img.row(y);
        for (int x = 0; x < img.width(); ++x) {
            const std::uint8_t* px = row + static_cast<std::size_t>(x) * static_cast<std::size_t>(ch);
            if (color) {
                for (int c = 0; c < 3; ++c) out.push_back(ch >= 3 ? px[c] : px[0]);
            } else {
                // BT.601, tam sayıyla yuvarlanmış: round(0.299 R + 0.587 G + 0.114 B) — ops::grayscale ile aynı
                out.push_back(ch >= 3 ? static_cast<std::uint8_t>((299 * px[0] + 587 * px[1] + 114 * px[2] + 500) / 1000)
                                      : px[0]);
            }
        }
    }
    return out;
}

} // namespace imglib::detail
