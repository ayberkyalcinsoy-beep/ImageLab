// Renk (HSV), Canny, bilateral, serbest döndürme, gürültü, dithering, mozaik, vinyet ve Hough testleri.
#include <imglib/ops/effects.hpp>
#include <imglib/ops/geometry.hpp>
#include <imglib/ops/hough.hpp>
#include <imglib/ops/neighborhood.hpp>
#include <imglib/ops/point.hpp>
#include <imglib/ops/segmentation.hpp>
#include <imglib/parallel.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>
#include <set>
#include <vector>

using namespace imglib;
using namespace imglib::ops;

namespace {

void fillRect(Image& img, int x0, int y0, int x1, int y1, std::uint8_t value) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (int c = 0; c < img.channels(); ++c) img.at(x, y, c) = value;
}

struct Stats {
    double mean = 0.0;
    double stddev = 0.0;
};

// Dikdörtgen bölgenin (kanal 0) ortalaması ve standart sapması.
Stats regionStats(const Image& img, int x0, int y0, int x1, int y1) {
    double sum = 0.0, sq = 0.0;
    int n = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const double v = img.at(x, y, 0);
            sum += v;
            sq += v * v;
            ++n;
        }
    const double mean = sum / n;
    return {mean, std::sqrt(std::max(0.0, sq / n - mean * mean))};
}

double meanOf(const Image& img) {
    double sum = 0.0;
    for (const std::uint8_t v : img) sum += v;
    return sum / static_cast<double>(img.size());
}

} // namespace

// ---------------------------------------------------------------- HSV

TEST(Hsv, KnownColors) {
    const Hsv red = rgbToHsv(255, 0, 0);
    EXPECT_DOUBLE_EQ(red.h, 0.0);
    EXPECT_DOUBLE_EQ(red.s, 1.0);
    EXPECT_DOUBLE_EQ(red.v, 1.0);
    EXPECT_DOUBLE_EQ(rgbToHsv(0, 255, 0).h, 120.0);
    EXPECT_DOUBLE_EQ(rgbToHsv(0, 0, 255).h, 240.0);
    EXPECT_DOUBLE_EQ(rgbToHsv(255, 255, 0).h, 60.0);
    const Hsv gray = rgbToHsv(128, 128, 128);
    EXPECT_DOUBLE_EQ(gray.s, 0.0);
    EXPECT_DOUBLE_EQ(gray.v, 128.0 / 255.0);
    using Rgb = std::array<std::uint8_t, 3>;
    EXPECT_EQ(hsvToRgb({120.0, 1.0, 1.0}), (Rgb{0, 255, 0}));
    EXPECT_EQ(hsvToRgb({-120.0, 1.0, 1.0}), (Rgb{0, 0, 255})); // açı çember üzerinde: −120° = 240°
    EXPECT_EQ(hsvToRgb({480.0, 1.0, 1.0}), (Rgb{0, 255, 0}));
    EXPECT_EQ(hsvToRgb({0.0, 0.0, 0.5}), (Rgb{128, 128, 128}));
}

TEST(Hsv, RoundTripIsLossless) {
    for (int r = 0; r < 256; r += 3)
        for (int g = 0; g < 256; g += 3)
            for (int b = 0; b < 256; b += 3) {
                const auto rgb = hsvToRgb(rgbToHsv(static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g),
                                                   static_cast<std::uint8_t>(b)));
                ASSERT_EQ(rgb[0], r);
                ASSERT_EQ(rgb[1], g);
                ASSERT_EQ(rgb[2], b);
            }
}

TEST(Hsv, AdjustImage) {
    const Image rgb = test::pattern(16, 8, 3);
    EXPECT_TRUE(adjustHsv(rgb, 0.0, 1.0, 1.0) == rgb);
    EXPECT_TRUE(adjustHsv(rgb, 360.0, 1.0, 1.0) == rgb);
    // Saf kırmızı + 120° → saf yeşil.
    Image red(4, 4, 3);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) red.at(x, y, 0) = 255;
    const Image green = adjustHsv(red, 120.0, 1.0, 1.0);
    EXPECT_EQ(green.at(2, 2, 0), 0);
    EXPECT_EQ(green.at(2, 2, 1), 255);
    EXPECT_EQ(green.at(2, 2, 2), 0);
    // Doygunluk 0 → gri: üç kanal eşit.
    const Image desaturated = adjustHsv(rgb, 0.0, 0.0, 1.0);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 16; ++x) {
            ASSERT_EQ(desaturated.at(x, y, 0), desaturated.at(x, y, 1));
            ASSERT_EQ(desaturated.at(x, y, 1), desaturated.at(x, y, 2));
        }
    // Gri görüntüde ton yok: yalnızca parlaklık ölçeklenir. Alfa korunur.
    const Image gray = test::pattern(10, 6, 1);
    EXPECT_TRUE(adjustHsv(gray, 90.0, 2.0, 1.0) == gray);
    EXPECT_EQ(adjustHsv(gray, 0.0, 1.0, 0.5).at(3, 2, 0), saturateByte(gray.at(3, 2, 0) * 0.5));
    const Image rgba = test::pattern(9, 5, 4);
    const Image shifted = adjustHsv(rgba, 45.0, 1.5, 0.8);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 9; ++x) ASSERT_EQ(shifted.at(x, y, 3), rgba.at(x, y, 3));
    EXPECT_THROW((void)adjustHsv(rgb, 0.0, -1.0, 1.0), std::invalid_argument);
    EXPECT_THROW((void)adjustHsv(rgb, std::nan(""), 1.0, 1.0), std::invalid_argument);
}

// ---------------------------------------------------------------- Canny

TEST(Canny, ThinClosedContourAroundSquare) {
    Image img(60, 60, 1);
    fillRect(img, 20, 20, 39, 39, 200);
    const Image edges = canny(img, 1.0, 40, 100);
    ASSERT_EQ(edges.channels(), 1);
    int count = 0;
    for (int y = 0; y < 60; ++y)
        for (int x = 0; x < 60; ++x) {
            const int v = edges.at(x, y, 0);
            ASSERT_TRUE(v == 0 || v == 255);
            if (v == 0) continue;
            ++count;
            // Her kenar pikseli karenin sınırına en çok 2 piksel uzakta.
            const int dx = std::max({20 - x, x - 39, 0});
            const int dy = std::max({20 - y, y - 39, 0});
            const bool nearBorder = (std::abs(x - 19) <= 2 || std::abs(x - 40) <= 2 || std::abs(y - 19) <= 2 ||
                                     std::abs(y - 40) <= 2) &&
                                    dx <= 2 && dy <= 2;
            EXPECT_TRUE(nearBorder) << x << "," << y;
        }
    EXPECT_GE(count, 60);  // çevre ≈ 4 × 20
    EXPECT_LE(count, 100); // bir piksel kalınlığında
    EXPECT_EQ(labelComponents(edges).count(), 1); // kopuksuz, kapalı tek çizgi
}

TEST(Canny, FlatImageSwappedThresholdsAndErrors) {
    EXPECT_TRUE(canny(Image(30, 20, 3, 90), 1.4, 40, 100) == Image(30, 20, 1, 0));
    const Image img = test::gradient(64, 48);
    EXPECT_TRUE(canny(img, 1.0, 100, 40) == canny(img, 1.0, 40, 100));
    const Image photo = test::pattern(64, 48, 3);
    const auto edgeCount = [](const Image& e) { return std::count(e.begin(), e.end(), std::uint8_t{255}); };
    EXPECT_GE(edgeCount(canny(photo, 1.0, 20, 50)), edgeCount(canny(photo, 1.0, 80, 200))); // yüksek eşik → az kenar
    EXPECT_THROW((void)canny(img, 1.0, -1, 10), std::invalid_argument);
    EXPECT_NO_THROW((void)canny(test::pattern(1, 1, 1), 0.0, 1, 2)); // 1 × 1 ve yumuşatmasız
}

// ---------------------------------------------------------------- bilateral

TEST(Bilateral, SmoothsNoiseButKeepsTheEdge) {
    Image step(64, 32, 1);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 64; ++x) step.at(x, y, 0) = x < 32 ? 50 : 200;
    const Image noisy = addNoise(step, NoiseType::Gaussian, 10.0, 3);
    const Image out = bilateral(noisy, 3.0, 30.0);
    EXPECT_LT(regionStats(out, 4, 4, 24, 27).stddev, regionStats(noisy, 4, 4, 24, 27).stddev * 0.5);
    // Kenarın iki yanı kendi tonunda kalır; Gauss bulanıklığı ise kenarı yayar.
    EXPECT_NEAR(regionStats(out, 30, 4, 30, 27).mean, 50.0, 8.0);
    EXPECT_NEAR(regionStats(out, 33, 4, 33, 27).mean, 200.0, 8.0);
    EXPECT_GT(regionStats(gaussianBlur(noisy, 3.0), 30, 4, 30, 27).mean, 75.0);
    EXPECT_TRUE(bilateral(Image(20, 10, 3, 77), 2.0, 20.0) == Image(20, 10, 3, 77));
    const Image rgba = test::pattern(12, 9, 4);
    const Image filtered = bilateral(rgba, 1.5, 25.0);
    for (int y = 0; y < 9; ++y)
        for (int x = 0; x < 12; ++x) ASSERT_EQ(filtered.at(x, y, 3), rgba.at(x, y, 3));
    EXPECT_THROW((void)bilateral(rgba, 0.0, 10.0), std::invalid_argument);
    EXPECT_THROW((void)bilateral(rgba, 1.0, 0.0), std::invalid_argument);
}

// ---------------------------------------------------------------- serbest döndürme

TEST(Rotate, QuarterTurnsMatchRotate90) {
    const Image src = test::pattern(13, 7, 3);
    EXPECT_TRUE(rotate(src, 90.0, true, Interp::Nearest) == rotate90(src, 1));
    EXPECT_TRUE(rotate(src, 90.0, true, Interp::Bilinear) == rotate90(src, 1));
    EXPECT_TRUE(rotate(src, -90.0) == rotate90(src, -1));
    EXPECT_TRUE(rotate(src, 180.0) == rotate90(src, 2));
    EXPECT_TRUE(rotate(src, 0.0, false) == src);
    EXPECT_TRUE(rotate(src, 360.0) == src);
}

TEST(Rotate, ExpandsCanvasAndFillsBackground) {
    const Image src(40, 20, 3, 100);
    const Image turned = rotate(src, 45.0, true, Interp::Bilinear, 255);
    EXPECT_EQ(turned.width(), 43); // ⌈40 cos 45° + 20 sin 45°⌉
    EXPECT_EQ(turned.height(), 43);
    for (int c = 0; c < 3; ++c) {
        EXPECT_EQ(turned.at(0, 0, c), 255);   // köşe boş alan
        EXPECT_EQ(turned.at(21, 21, c), 100); // merkez görüntü
    }
    const Image same = rotate(src, 30.0, false);
    EXPECT_EQ(same.width(), 40);
    EXPECT_EQ(same.height(), 20);
    EXPECT_EQ(same.at(0, 0, 0), 0);
    const Image rgba(10, 10, 4, 200);
    EXPECT_EQ(rotate(rgba, 45.0).at(0, 0, 3), 0); // alfalı görüntüde köşe saydam
    EXPECT_THROW((void)rotate(src, std::nan("")), std::invalid_argument);
}

// ---------------------------------------------------------------- gürültü

TEST(Noise, SaltPepperIsDeterministicAndHasTheRequestedDensity) {
    const Image src(80, 60, 3, 128);
    const Image a = addNoise(src, NoiseType::SaltPepper, 10.0, 7);
    EXPECT_TRUE(a == addNoise(src, NoiseType::SaltPepper, 10.0, 7));
    EXPECT_FALSE(a == addNoise(src, NoiseType::SaltPepper, 10.0, 8));
    int changed = 0;
    for (int y = 0; y < 60; ++y)
        for (int x = 0; x < 80; ++x) {
            if (a.at(x, y, 0) == 128) continue;
            ++changed;
            ASSERT_TRUE(a.at(x, y, 0) == 0 || a.at(x, y, 0) == 255);
            ASSERT_EQ(a.at(x, y, 1), a.at(x, y, 0)); // pikselin bütün kanalları aynı
            ASSERT_EQ(a.at(x, y, 2), a.at(x, y, 0));
        }
    EXPECT_NEAR(changed / 4800.0, 0.10, 0.025);
    EXPECT_TRUE(addNoise(src, NoiseType::SaltPepper, 0.0) == src);
    EXPECT_THROW((void)addNoise(src, NoiseType::SaltPepper, 150.0), std::invalid_argument);
}

TEST(Noise, GaussianHasZeroMeanAndRequestedSigma) {
    const Image src(96, 64, 3, 128);
    const Image noisy = addNoise(src, NoiseType::Gaussian, 20.0, 3);
    double sum = 0.0, sq = 0.0;
    for (const std::uint8_t v : noisy) {
        sum += v - 128.0;
        sq += (v - 128.0) * (v - 128.0);
    }
    const double n = static_cast<double>(noisy.size());
    EXPECT_NEAR(sum / n, 0.0, 1.0);
    EXPECT_NEAR(std::sqrt(sq / n), 20.0, 1.0);
    // İş parçacığı sayısı sonucu değiştirmez: her satırın kendi üreteci var.
    setThreadCount(1);
    const Image single = addNoise(src, NoiseType::Gaussian, 20.0, 3);
    setThreadCount(0);
    EXPECT_TRUE(single == noisy);
}

// ---------------------------------------------------------------- Floyd–Steinberg

TEST(Dither, UsesOnlyPaletteTonesAndKeepsBrightness) {
    const Image ramp = toRgb(grayscale(test::gradient(128, 32)));
    const Image bw = ditherFloydSteinberg(ramp, 2, false);
    ASSERT_EQ(bw.channels(), 1);
    for (const std::uint8_t v : bw) ASSERT_TRUE(v == 0 || v == 255);
    EXPECT_NEAR(meanOf(bw), meanOf(grayscale(ramp)), 2.0);
    // Yerel parlaklık da korunur: 16 sütunluk şeritlerin ortalaması.
    const Image gray = grayscale(ramp);
    for (int x0 = 0; x0 < 128; x0 += 16)
        EXPECT_NEAR(regionStats(bw, x0, 0, x0 + 15, 31).mean, regionStats(gray, x0, 0, x0 + 15, 31).mean, 14.0) << x0;
    const Image four = ditherFloydSteinberg(ramp, 4, false);
    const std::set<int> allowed{0, 85, 170, 255};
    for (const std::uint8_t v : four) ASSERT_TRUE(allowed.contains(v)) << int(v);
    const Image color = ditherFloydSteinberg(test::pattern(30, 20, 3), 2, true);
    ASSERT_EQ(color.channels(), 3);
    for (const std::uint8_t v : color) ASSERT_TRUE(v == 0 || v == 255);
    EXPECT_TRUE(ditherFloydSteinberg(ramp, 256, true) == ramp); // 256 ton: yuvarlama hatası yok
    EXPECT_THROW((void)ditherFloydSteinberg(ramp, 1), std::invalid_argument);
}

// ---------------------------------------------------------------- mozaik ve vinyet

TEST(Pixelate, BlocksAreUniformAverages) {
    const Image src = test::pattern(10, 7, 3);
    const Image out = pixelate(src, 4);
    const auto check = [&](int x0, int y0, int x1, int y1) {
        for (int c = 0; c < 3; ++c) {
            int sum = 0, n = 0;
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    sum += src.at(x, y, c);
                    ++n;
                }
            const int mean = (sum + n / 2) / n;
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) ASSERT_EQ(out.at(x, y, c), mean) << x << "," << y;
        }
    };
    check(0, 0, 3, 3);
    check(4, 0, 7, 3);
    check(8, 4, 9, 6); // sağ alt köşede yarım kare
    EXPECT_TRUE(pixelate(src, 1) == src);
    EXPECT_THROW((void)pixelate(src, 0), std::invalid_argument);
}

TEST(Vignette, DarkensCornersKeepsCenter) {
    const Image src(101, 61, 3, 200);
    const Image out = vignette(src, 0.8, 0.3);
    EXPECT_EQ(out.at(50, 30, 0), 200);
    EXPECT_LT(out.at(0, 0, 0), 70);
    int previous = 256;
    for (int i = 0; i <= 50; i += 5) { // merkezden köşeye: hiç aydınlanmaz
        const int v = out.at(50 - i, 30 - i * 30 / 50, 0);
        EXPECT_LE(v, previous);
        previous = v;
    }
    EXPECT_TRUE(vignette(src, 0.0) == src);
    EXPECT_THROW((void)vignette(src, 1.5), std::invalid_argument);
    EXPECT_THROW((void)vignette(src, 0.5, 1.0), std::invalid_argument);
}

// ---------------------------------------------------------------- Hough

TEST(Hough, FindsHorizontalAndVerticalLines) {
    Image img(120, 80, 1);
    fillRect(img, 0, 20, 119, 20, 255); // y = 20
    fillRect(img, 70, 0, 70, 79, 255);  // x = 70
    const std::vector<HoughLine> lines = houghLines(img, 5, 40);
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_NEAR(lines[0].theta, std::numbers::pi / 2, 1e-9); // en çok oy: 120 piksellik yatay doğru
    EXPECT_NEAR(lines[0].rho, 20.0, 0.5);
    EXPECT_EQ(lines[0].votes, 120);
    EXPECT_NEAR(lines[1].theta, 0.0, 1e-9);
    EXPECT_NEAR(lines[1].rho, 70.0, 0.5);
    EXPECT_EQ(lines[1].votes, 80);
    const Image drawn = drawLines(img, lines, {255, 0, 0}, 1);
    ASSERT_EQ(drawn.channels(), 3);
    EXPECT_EQ(drawn.at(5, 20, 0), 255);
    EXPECT_EQ(drawn.at(5, 20, 1), 0);
    EXPECT_EQ(drawn.at(70, 60, 0), 255);
}

TEST(Hough, FindsDiagonalLine) {
    Image img(100, 100, 1);
    for (int x = 0; x < 70; ++x) img.at(x, x + 10, 0) = 255; // y = x + 10
    const std::vector<HoughLine> lines = houghLines(img, 3, 30);
    ASSERT_FALSE(lines.empty());
    EXPECT_NEAR(lines[0].theta * 180.0 / std::numbers::pi, 135.0, 0.5);
    EXPECT_NEAR(lines[0].rho, 10.0 / std::sqrt(2.0), 1.0);
    EXPECT_EQ(lines[0].votes, 70);
    EXPECT_TRUE(houghLines(Image(50, 50, 1), 3, 10).empty()); // kenar yok → doğru yok
    EXPECT_THROW((void)houghLines(img, 0, 10), std::invalid_argument);
}
