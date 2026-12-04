#include <imglib/ops/histogram.hpp>

#include <imglib/parallel.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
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
    // Her parça kendi yerel histogramını sayar, sonra toplama eklenir (tam sayı toplamı: sıra önemsiz).
    Histogram h{};
    std::mutex mutex;
    const auto step = static_cast<std::size_t>(ch);
    const std::size_t len = src.rowSize();
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            Histogram local{};
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* r = src.row(y);
                for (std::size_t i = static_cast<std::size_t>(channel); i < len; i += step) ++local[r[i]];
            }
            const std::lock_guard lock(mutex);
            for (std::size_t v = 0; v < local.size(); ++v) h[v] += local[v];
        },
        std::max(rowGrain(src.width(), 1, 0.5), 8));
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

    Image dst = src; // alfa (varsa) olduğu gibi kalır
    const int w = src.width();
    const auto step = static_cast<std::size_t>(ch);
    if (mode == ColorMode::PerChannel) {
        const std::array<Lut, 3> luts{equalizationLut(histogram(src, 0)), equalizationLut(histogram(src, 1)),
                                      equalizationLut(histogram(src, 2))};
        parallelFor(
            0, src.height(),
            [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    std::uint8_t* p = dst.row(y);
                    for (int x = 0; x < w; ++x, p += step)
                        for (std::size_t c = 0; c < 3; ++c) p[c] = luts[c][p[c]];
                }
            },
            rowGrain(w, ch, 0.25));
        return dst;
    }

    // Parlaklığa göre: Y' = lut[Y]. Üç kanala aynı fark (Y' − Y) eklenince yeni parlaklık tam Y' olur
    // (ağırlıkların toplamı 1), kanallar arasındaki farklar (renk tonu) korunur.
    const Image gray = grayscale(src);
    const Lut lut = equalizationLut(histogram(gray, 0));
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* g = gray.row(y);
                std::uint8_t* p = dst.row(y);
                for (int x = 0; x < w; ++x, p += step) {
                    const int delta = lut[g[x]] - g[x];
                    for (std::size_t c = 0; c < 3; ++c) p[c] = clampByte(p[c] + delta);
                }
            }
        },
        rowGrain(w, ch, 0.5));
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
