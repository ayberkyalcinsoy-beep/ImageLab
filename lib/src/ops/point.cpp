// Nokta işlemleri. Ağır işin çoğu applyLut'ta: tablo bir kez hesaplanır, pikseller tek geçişte eşlenir.
#include <imglib/ops/point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace imglib::ops {
namespace {

// 2 ve 4 kanallı görüntülerde son kanal alfadır; renk işlemleri ona dokunmaz.
constexpr int colorChannels(int channels) noexcept {
    return (channels == 2 || channels == 4) ? channels - 1 : channels;
}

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
    const std::uint8_t* s = src.data();
    std::uint8_t* d = dst.data();
    const std::size_t n = src.size();
    const auto ch = static_cast<std::size_t>(src.channels());
    const auto color = static_cast<std::size_t>(colorChannels(src.channels()));
    if (color == ch) {
        for (std::size_t i = 0; i < n; ++i) d[i] = lut[s[i]];
    } else {
        for (std::size_t i = 0; i < n; ++i) d[i] = (i % ch) < color ? lut[s[i]] : s[i];
    }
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
    const std::uint8_t* s = src.data();
    std::uint8_t* d = dst.data();
    const std::size_t n = src.pixelCount();
    for (std::size_t i = 0; i < n; ++i, s += ch) d[i] = ch >= 3 ? lumaByte(s[0], s[1], s[2]) : s[0];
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
    const std::uint8_t* s = src.data();
    std::uint8_t* d = dst.data();
    const std::size_t n = src.pixelCount();
    for (std::size_t i = 0; i < n; ++i, s += ch, d += 3) {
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
    return dst;
}

Image posterize(const Image& src, int levels) {
    return applyLut(src, posterizeLut(levels));
}

} // namespace imglib::ops
