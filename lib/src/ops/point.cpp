// Nokta işlemleri. Ağır işin çoğu applyLut'ta: tablo bir kez hesaplanır, pikseller tek geçişte eşlenir.
#include <imglib/ops/point.hpp>

#include <imglib/parallel.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace imglib::ops {
namespace {

// BT.601 parlaklık, tam sayı aritmetiğiyle yuvarlanmış: round(0.299 R + 0.587 G + 0.114 B)
constexpr std::uint8_t lumaByte(int r, int g, int b) noexcept {
    return static_cast<std::uint8_t>((299 * r + 587 * g + 114 * b + 500) / 1000);
}

template <class F>
Lut makeLut(F&& f) {
    Lut lut{};
    for (int v = 0; v < 256; ++v) lut[static_cast<std::size_t>(v)] = f(v);
    return lut;
}

} // namespace

Image applyLut(const Image& src, const Lut& lut) {
    requireNonEmpty(src, "applyLut");
    Image dst(src.width(), src.height(), src.channels());
    const std::size_t len = src.rowSize();
    const auto ch = static_cast<std::size_t>(src.channels());
    const auto color = static_cast<std::size_t>(colorChannels(src.channels()));
    // Satırlar bağımsız. Tablo bakışı çok ucuz olduğundan parçalar büyük tutulur (~256 bin eleman):
    // küçük görüntülerde iş parçacığı hiç açılmaz.
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* s = src.row(y);
                std::uint8_t* d = dst.row(y);
                if (color == ch) {
                    for (std::size_t i = 0; i < len; ++i) d[i] = lut[s[i]];
                } else {
                    for (std::size_t i = 0; i < len; i += ch) {
                        for (std::size_t c = 0; c < color; ++c) d[i + c] = lut[s[i + c]];
                        d[i + color] = s[i + color]; // alfa olduğu gibi kalır
                    }
                }
            }
        },
        rowGrain(src.width(), src.channels(), 0.125));
    return dst;
}

Lut identityLut() noexcept {
    return makeLut([](int v) { return static_cast<std::uint8_t>(v); });
}

Lut invertLut() noexcept {
    return makeLut([](int v) { return static_cast<std::uint8_t>(255 - v); });
}

Lut brightnessContrastLut(double brightness, double contrast) {
    if (!std::isfinite(brightness) || !std::isfinite(contrast) || contrast < 0.0)
        throw std::invalid_argument("brightnessContrast: parlaklık sonlu, kontrast ≥ 0 olmalı");
    return makeLut([=](int v) { return saturateByte(contrast * (v - 127.5) + 127.5 + brightness); });
}

Lut gammaLut(double gamma) {
    if (!(gamma > 0.0) || !std::isfinite(gamma)) throw std::invalid_argument("gamma: γ > 0 olmalı");
    const double exponent = 1.0 / gamma;
    return makeLut([=](int v) { return saturateByte(255.0 * std::pow(v / 255.0, exponent)); });
}

Lut posterizeLut(int levels) {
    if (levels < 2 || levels > 256) throw std::invalid_argument("posterize: seviye sayısı 2-256 aralığında olmalı");
    return makeLut([=](int v) {
        const int bucket = v * levels / 256; // 0 … levels-1
        return static_cast<std::uint8_t>((bucket * 255 + (levels - 1) / 2) / (levels - 1));
    });
}

Image grayscale(const Image& src) {
    requireNonEmpty(src, "grayscale");
    const int ch = src.channels();
    if (ch == 1) return src;
    Image dst(src.width(), src.height(), 1);
    const int w = src.width();
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* s = src.row(y);
                std::uint8_t* d = dst.row(y);
                for (int x = 0; x < w; ++x, s += ch) d[x] = ch >= 3 ? lumaByte(s[0], s[1], s[2]) : s[0];
            }
        },
        rowGrain(w, ch, 0.25));
    return dst;
}

Image toRgb(const Image& src) {
    requireNonEmpty(src, "toRgb");
    const int ch = src.channels();
    if (ch == 3) return src;
    Image dst(src.width(), src.height(), 3);
    const std::uint8_t* s = src.data();
    std::uint8_t* d = dst.data();
    const std::size_t n = src.pixelCount();
    for (std::size_t i = 0; i < n; ++i, s += ch, d += 3) {
        if (ch < 3) {
            d[0] = d[1] = d[2] = s[0];
        } else {
            d[0] = s[0];
            d[1] = s[1];
            d[2] = s[2];
        }
    }
    return dst;
}

Image invert(const Image& src) {
    return applyLut(src, invertLut());
}

Image brightnessContrast(const Image& src, double brightness, double contrast) {
    return applyLut(src, brightnessContrastLut(brightness, contrast));
}

Image gammaCorrection(const Image& src, double gamma) {
    return applyLut(src, gammaLut(gamma));
}

Image threshold(const Image& src, int level) {
    const Lut lut = makeLut([=](int v) { return static_cast<std::uint8_t>(v >= level ? 255 : 0); });
    return applyLut(grayscale(src), lut);
}

Image sepia(const Image& src, double amount) {
    requireNonEmpty(src, "sepia");
    if (!(amount >= 0.0 && amount <= 1.0)) throw std::invalid_argument("sepia: yoğunluk 0-1 aralığında olmalı");
    Image dst(src.width(), src.height(), 3);
    const int ch = src.channels();
    const int w = src.width();
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* s = src.row(y);
                std::uint8_t* d = dst.row(y);
                for (int x = 0; x < w; ++x, s += ch, d += 3) {
                    const double r = s[0];
                    const double g = ch >= 3 ? s[1] : s[0];
                    const double b = ch >= 3 ? s[2] : s[0];
                    // Klasik sepya matrisi; sonuç önce 255'e kırpılır, sonra özgün renkle karıştırılır.
                    const double sr = std::min(255.0, 0.393 * r + 0.769 * g + 0.189 * b);
                    const double sg = std::min(255.0, 0.349 * r + 0.686 * g + 0.168 * b);
                    const double sb = std::min(255.0, 0.272 * r + 0.534 * g + 0.131 * b);
                    d[0] = saturateByte(r + amount * (sr - r));
                    d[1] = saturateByte(g + amount * (sg - g));
                    d[2] = saturateByte(b + amount * (sb - b));
                }
            }
        },
        rowGrain(w, 3, 2.0));
    return dst;
}

Image posterize(const Image& src, int levels) {
    return applyLut(src, posterizeLut(levels));
}

// ---------------------------------------------------------------- HSV

Hsv rgbToHsv(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept {
    const int hi = std::max({r, g, b});
    const int lo = std::min({r, g, b});
    const int delta = hi - lo;
    Hsv out;
    out.v = hi / 255.0;
    if (delta == 0) return out; // gri: ton ve doygunluk tanımsız, 0 alınır
    out.s = static_cast<double>(delta) / hi;
    const double d = delta;
    double h = 0.0; // altıgen üzerindeki konum, 60° birim
    if (hi == r)
        h = (g - b) / d; // kırmızı ile sarı / eflatun arası: −1 … 1
    else if (hi == g)
        h = 2.0 + (b - r) / d;
    else
        h = 4.0 + (r - g) / d;
    h *= 60.0;
    out.h = h < 0.0 ? h + 360.0 : h;
    return out;
}

std::array<std::uint8_t, 3> hsvToRgb(const Hsv& hsv) noexcept {
    double h = std::fmod(hsv.h, 360.0);
    if (h < 0.0) h += 360.0;
    if (!(h < 360.0)) h = 0.0; // NaN ya da yuvarlama ile tam 360
    const double v = std::clamp(hsv.v, 0.0, 1.0) * 255.0;
    const double c = v * std::clamp(hsv.s, 0.0, 1.0); // renk genişliği (chroma)
    const double sector = h / 60.0;                    // 0 … 6
    const double x = c * (1.0 - std::abs(std::fmod(sector, 2.0) - 1.0));
    const double m = v - c;
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    switch (static_cast<int>(sector)) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }
    return {saturateByte(r + m), saturateByte(g + m), saturateByte(b + m)};
}

Image adjustHsv(const Image& src, double hueShift, double saturation, double value) {
    requireNonEmpty(src, "adjustHsv");
    if (!std::isfinite(hueShift) || !std::isfinite(saturation) || !std::isfinite(value) || saturation < 0.0 ||
        value < 0.0)
        throw std::invalid_argument("adjustHsv: ton sonlu, doygunluk ve parlaklık çarpanı ≥ 0 olmalı");
    const int ch = src.channels();
    if (ch < 3) // gri görüntüde ton yok, doygunluk 0: yalnızca parlaklık ölçeklenir
        return applyLut(src, makeLut([=](int v) { return saturateByte(v * value); }));
    const int w = src.width();
    Image dst(w, src.height(), ch);
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* s = src.row(y);
                std::uint8_t* d = dst.row(y);
                for (int x = 0; x < w; ++x, s += ch, d += ch) {
                    Hsv hsv = rgbToHsv(s[0], s[1], s[2]);
                    hsv.h += hueShift;
                    hsv.s = std::min(1.0, hsv.s * saturation);
                    hsv.v = std::min(1.0, hsv.v * value);
                    const std::array<std::uint8_t, 3> rgb = hsvToRgb(hsv);
                    std::copy(rgb.begin(), rgb.end(), d);
                    if (ch == 4) d[3] = s[3]; // alfa
                }
            }
        },
        rowGrain(w, ch, 8.0));
    return dst;
}

} // namespace imglib::ops
