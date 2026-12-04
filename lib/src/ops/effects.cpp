// Efektler: gürültü, Floyd–Steinberg, piksel mozaiği, vinyet.
#include <imglib/ops/effects.hpp>

#include <imglib/ops/point.hpp>
#include <imglib/parallel.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace imglib::ops {
namespace {

// SplitMix64: tek 64 bitlik durumla çalışan, tanımı sabit (her derleyicide aynı dizi) hızlı üreteç.
// std::normal_distribution derleyiciden derleyiciye farklı sayı üretebilir; testlerin ve tariflerin
// her yerde aynı sonucu vermesi için dönüşümler de burada yazılı.
class SplitMix64 {
public:
    explicit SplitMix64(std::uint64_t seed) noexcept : state_(seed) {}

    std::uint64_t next() noexcept {
        std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    // (0, 1) aralığında düzgün dağılım: 53 bit, uçlar hiç gelmez (log(0) olmaz).
    double uniform() noexcept { return (static_cast<double>(next() >> 11) + 0.5) * 0x1.0p-53; }
    // Standart normal dağılım (Box–Muller).
    double normal() noexcept {
        const double radius = std::sqrt(-2.0 * std::log(uniform()));
        return radius * std::cos(2.0 * std::numbers::pi * uniform());
    }

private:
    std::uint64_t state_;
};

SplitMix64 rowRng(std::uint32_t seed, int y) noexcept {
    return SplitMix64((static_cast<std::uint64_t>(seed) << 32) ^ (static_cast<std::uint64_t>(y) * 0xD1B54A32D192ED03ULL));
}

} // namespace

Image addNoise(const Image& src, NoiseType type, double amount, std::uint32_t seed) {
    requireNonEmpty(src, "addNoise");
    const double limit = type == NoiseType::SaltPepper ? 100.0 : 255.0;
    if (!(amount >= 0.0 && amount <= limit))
        throw std::invalid_argument("imglib::addNoise: miktar 0–" + std::to_string(static_cast<int>(limit)) +
                                    " aralığında olmalı");
    Image dst = src;
    if (amount == 0.0) return dst;
    const int w = src.width();
    const int ch = src.channels();
    const int color = colorChannels(ch);
    const double probability = amount / 100.0;
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                SplitMix64 rng = rowRng(seed, y);
                std::uint8_t* d = dst.row(y);
                for (int x = 0; x < w; ++x, d += ch) {
                    if (type == NoiseType::SaltPepper) {
                        if (rng.uniform() >= probability) continue;
                        const std::uint8_t v = (rng.next() & 1U) != 0 ? 255 : 0; // tuz ya da biber
                        std::fill(d, d + color, v);
                    } else {
                        for (int c = 0; c < color; ++c) d[c] = saturateByte(d[c] + amount * rng.normal());
                    }
                }
            }
        },
        rowGrain(w, ch, 4.0));
    return dst;
}

Image ditherFloydSteinberg(const Image& src, int levels, bool color) {
    requireNonEmpty(src, "ditherFloydSteinberg");
    if (levels < 2 || levels > 256)
        throw std::invalid_argument("imglib::ditherFloydSteinberg: ton sayısı 2–256 aralığında olmalı");
    Image dst = color ? src : grayscale(src);
    const int w = dst.width();
    const int h = dst.height();
    const int ch = dst.channels();
    const int cc = colorChannels(ch);
    const double stepSize = 255.0 / (levels - 1); // iki ton arası
    const auto quantize = [&](float v) {
        return static_cast<float>(std::round(static_cast<double>(v) / stepSize) * stepSize);
    };

    // Hata arabellekleri: bu satır ve alttaki satır, iki yanda birer piksel boşlukla (sınır kontrolü yok).
    const auto rowLen = static_cast<std::size_t>(w + 2) * static_cast<std::size_t>(cc);
    std::vector<float> current(rowLen, 0.0f);
    std::vector<float> below(rowLen, 0.0f);
    const auto slot = [cc](int x, int c) { return static_cast<std::size_t>(x + 1) * static_cast<std::size_t>(cc) + static_cast<std::size_t>(c); };

    // Hata sağa ve aşağı yayıldığından satırlar sırayla işlenmek zorunda (paralel değil).
    for (int y = 0; y < h; ++y) {
        std::uint8_t* d = dst.row(y);
        const bool leftToRight = y % 2 == 0;
        const int dir = leftToRight ? 1 : -1;
        for (int i = 0; i < w; ++i) {
            const int x = leftToRight ? i : w - 1 - i;
            for (int c = 0; c < cc; ++c) {
                std::uint8_t& pixel = d[static_cast<std::size_t>(x) * static_cast<std::size_t>(ch) + static_cast<std::size_t>(c)];
                const float wanted = std::clamp(pixel + current[slot(x, c)], 0.0f, 255.0f);
                const float got = quantize(wanted);
                pixel = saturateByte(got);
                const float error = wanted - got;
                current[slot(x + dir, c)] += error * (7.0f / 16.0f);
                below[slot(x - dir, c)] += error * (3.0f / 16.0f);
                below[slot(x, c)] += error * (5.0f / 16.0f);
                below[slot(x + dir, c)] += error * (1.0f / 16.0f);
            }
        }
        std::swap(current, below);
        std::fill(below.begin(), below.end(), 0.0f);
    }
    return dst;
}

Image pixelate(const Image& src, int block) {
    requireNonEmpty(src, "pixelate");
    if (block < 1 || block > 4096) throw std::invalid_argument("imglib::pixelate: kare boyu 1–4096 aralığında olmalı");
    if (block == 1) return src;
    const int w = src.width();
    const int h = src.height();
    const int ch = src.channels();
    const auto cc = static_cast<std::size_t>(ch);
    Image dst(w, h, ch);
    const int blockRows = (h + block - 1) / block;
    parallelFor(0, blockRows, [&](int b0, int b1) {
        std::vector<std::uint64_t> sum(cc);
        for (int by = b0; by < b1; ++by) {
            const int y0 = by * block;
            const int y1 = std::min(h, y0 + block);
            for (int x0 = 0; x0 < w; x0 += block) {
                const int x1 = std::min(w, x0 + block);
                std::fill(sum.begin(), sum.end(), 0);
                for (int y = y0; y < y1; ++y) {
                    const std::uint8_t* s = src.row(y);
                    for (int x = x0; x < x1; ++x)
                        for (std::size_t c = 0; c < cc; ++c) sum[c] += s[static_cast<std::size_t>(x) * cc + c];
                }
                const auto n = static_cast<std::uint64_t>(x1 - x0) * static_cast<std::uint64_t>(y1 - y0);
                std::vector<std::uint8_t> mean(cc);
                for (std::size_t c = 0; c < cc; ++c) mean[c] = static_cast<std::uint8_t>((sum[c] + n / 2) / n);
                for (int y = y0; y < y1; ++y) {
                    std::uint8_t* d = dst.row(y);
                    for (int x = x0; x < x1; ++x) std::copy(mean.begin(), mean.end(), d + static_cast<std::size_t>(x) * cc);
                }
            }
        }
    });
    return dst;
}

Image vignette(const Image& src, double strength, double start) {
    requireNonEmpty(src, "vignette");
    if (!(strength >= 0.0 && strength <= 1.0)) throw std::invalid_argument("imglib::vignette: güç 0–1 aralığında olmalı");
    if (!(start >= 0.0 && start < 1.0))
        throw std::invalid_argument("imglib::vignette: başlangıç 0 ile 1 arasında (1 hariç) olmalı");
    if (strength == 0.0) return src;
    const int w = src.width();
    const int h = src.height();
    const int ch = src.channels();
    const int color = colorChannels(ch);
    const double cx = w / 2.0;
    const double cy = h / 2.0;
    Image dst(w, h, ch);
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* s = src.row(y);
                std::uint8_t* d = dst.row(y);
                const double ny = (y + 0.5 - cy) / cy;
                for (int x = 0; x < w; ++x, s += ch, d += ch) {
                    const double nx = (x + 0.5 - cx) / cx;
                    const double dist = std::sqrt((nx * nx + ny * ny) / 2.0); // köşede 1
                    const double t = std::clamp((dist - start) / (1.0 - start), 0.0, 1.0);
                    const double factor = 1.0 - strength * t * t * (3.0 - 2.0 * t); // yumuşak basamak
                    for (int c = 0; c < color; ++c) d[c] = saturateByte(s[c] * factor);
                    if (color < ch) d[color] = s[color];
                }
            }
        },
        rowGrain(w, ch, 2.0));
    return dst;
}

} // namespace imglib::ops
