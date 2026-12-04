#include <imglib/ops/histogram.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <string>

namespace imglib::ops {
namespace {

std::uint64_t total(const Histogram& h) {
    return std::accumulate(h.begin(), h.end(), std::uint64_t{0});
}

int colorChannels(const Image& img) {
    return img.channels() >= 3 ? 3 : 1; // alfa sayılmaz
}

} // namespace

Histogram histogram(const Image& src, int channel) {
    requireNonEmpty(src, "histogram");
    const int ch = src.channels();
    if (channel < 0 || channel >= ch)
        throw std::invalid_argument("imglib::histogram: kanal 0–" + std::to_string(ch - 1) + " aralığında olmalı");
    Histogram h{};
    const std::uint8_t* p = src.data();
    const auto step = static_cast<std::size_t>(ch);
    for (std::size_t i = static_cast<std::size_t>(channel), n = src.size(); i < n; i += step) ++h[p[i]];
    return h;
}

Histogram lumaHistogram(const Image& src) {
    requireNonEmpty(src, "lumaHistogram");
    if (src.channels() < 3) return histogram(src, 0);
    return histogram(grayscale(src), 0);
}

ToneRange percentileRange(const Histogram& h, double clipPercent) {
    if (!(clipPercent >= 0.0) || clipPercent >= 50.0)
        throw std::invalid_argument("imglib::percentileRange: kırpma yüzdesi 0 ile 50 arasında olmalı");
    const std::uint64_t n = total(h);
    if (n == 0) return {0, 255};
    const auto skip = static_cast<std::uint64_t>(std::floor(static_cast<double>(n) * clipPercent / 100.0));
    int low = 0;
    for (std::uint64_t seen = 0; low < 255; ++low) {
        seen += h[static_cast<std::size_t>(low)];
        if (seen > skip) break;
    }
    int high = 255;
    for (std::uint64_t seen = 0; high > 0; --high) {
        seen += h[static_cast<std::size_t>(high)];
        if (seen > skip) break;
    }
    return {low, std::max(low, high)};
}

ToneRange toneRange(const Image& src, double clipPercent) {
    requireNonEmpty(src, "toneRange");
    Histogram combined{};
    for (int c = 0; c < colorChannels(src); ++c) {
        const Histogram h = histogram(src, c);
        for (std::size_t v = 0; v < h.size(); ++v) combined[v] += h[v];
    }
    return percentileRange(combined, clipPercent);
}

Lut equalizationLut(const Histogram& h) {
    Lut lut = identityLut();
    const std::uint64_t n = total(h);
    const auto first = std::find_if(h.begin(), h.end(), [](std::uint32_t v) { return v > 0; });
    if (first == h.end() || *first == n) return lut; // boş ya da tek tonlu
    const std::uint64_t cdfMin = *first;
    const auto range = static_cast<double>(n - cdfMin);
    std::uint64_t cdf = 0;
    for (std::size_t v = 0; v < h.size(); ++v) {
        cdf += h[v];
        lut[v] = cdf < cdfMin ? 0 : saturateByte(static_cast<double>(cdf - cdfMin) * 255.0 / range);
    }
    return lut;
}

Image equalize(const Image& src, ColorMode mode) {
    requireNonEmpty(src, "equalize");
    const int ch = src.channels();
    if (ch < 3) return applyLut(src, equalizationLut(histogram(src, 0))); // gri (+ alfa)

    Image dst = src;
    std::uint8_t* d = dst.data();
    const std::size_t n = src.pixelCount();
    const auto step = static_cast<std::size_t>(ch);
    if (mode == ColorMode::PerChannel) {
        for (int c = 0; c < 3; ++c) {
            const Lut lut = equalizationLut(histogram(src, c));
            for (std::size_t i = static_cast<std::size_t>(c); i < n * step; i += step) d[i] = lut[d[i]];
        }
        return dst;
    }

    // Parlaklığa göre: Y' = lut[Y]. Üç kanala aynı fark (Y' − Y) eklenince yeni parlaklık tam Y' olur
    // (ağırlıkların toplamı 1), kanallar arasındaki farklar (renk tonu) korunur.
    const Image gray = grayscale(src);
    const Lut lut = equalizationLut(histogram(gray, 0));
    const std::uint8_t* y = gray.data();
    for (std::size_t i = 0; i < n; ++i) {
        const int delta = lut[y[i]] - y[i];
        std::uint8_t* p = d + i * step;
        for (int c = 0; c < 3; ++c) p[c] = clampByte(p[c] + delta);
    }
    return dst;
}

Image autoContrast(const Image& src, double clipPercent) {
    requireNonEmpty(src, "autoContrast");
    const ToneRange range = toneRange(src, clipPercent);
    if (range.high <= range.low) return src;
    Lut lut{};
    const double scale = 255.0 / static_cast<double>(range.high - range.low);
    for (std::size_t v = 0; v < lut.size(); ++v)
        lut[v] = saturateByte((static_cast<double>(v) - range.low) * scale);
    return applyLut(src, lut);
}

} // namespace imglib::ops
