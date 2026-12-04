// Histogram, eşitleme, otomatik kontrast.
#include <imglib/ops/histogram.hpp>
#include <imglib/ops/point.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <numeric>

using namespace imglib;

namespace {

std::uint64_t total(const Histogram& h) {
    return std::accumulate(h.begin(), h.end(), std::uint64_t{0});
}

std::pair<int, int> minMax(const Image& img) {
    const auto [lo, hi] = std::minmax_element(img.begin(), img.end());
    return {*lo, *hi};
}

} // namespace

TEST(Histogram, CountsSumToPixelCount) {
    const Image img = test::pattern(17, 13, 3);
    for (int c = 0; c < 3; ++c) EXPECT_EQ(total(ops::histogram(img, c)), 17u * 13u);
    EXPECT_EQ(total(ops::lumaHistogram(img)), 17u * 13u);
}

TEST(Histogram, KnownCounts) {
    Image img(4, 1, 1);
    img.at(0, 0) = 0;
    img.at(1, 0) = 0;
    img.at(2, 0) = 7;
    img.at(3, 0) = 255;
    const Histogram h = ops::histogram(img, 0);
    EXPECT_EQ(h[0], 2u);
    EXPECT_EQ(h[7], 1u);
    EXPECT_EQ(h[255], 1u);
    EXPECT_EQ(total(h), 4u);
}

TEST(Histogram, ChannelIsValidatedAndLumaMatchesGrayscale) {
    const Image img = test::pattern(8, 8, 3);
    EXPECT_THROW((void)ops::histogram(img, 3), std::invalid_argument);
    EXPECT_THROW((void)ops::histogram(img, -1), std::invalid_argument);
    EXPECT_EQ(ops::lumaHistogram(img), ops::histogram(ops::grayscale(img), 0));
}

TEST(Histogram, PercentileRange) {
    Histogram h{};
    h[10] = 1;  // aykırı koyu
    h[100] = 98;
    h[200] = 1; // aykırı açık
    EXPECT_EQ(ops::percentileRange(h, 0.0).low, 10);
    EXPECT_EQ(ops::percentileRange(h, 0.0).high, 200);
    EXPECT_EQ(ops::percentileRange(h, 1.0).low, 100); // uçlardan %1 (1 piksel) atılır
    EXPECT_EQ(ops::percentileRange(h, 1.0).high, 100);
    EXPECT_THROW((void)ops::percentileRange(h, 50.0), std::invalid_argument);
}

TEST(Equalize, TwoLevelsSpreadToFullRange) {
    Image img(10, 2, 1);
    for (int x = 0; x < 10; ++x) {
        img.at(x, 0) = 50;
        img.at(x, 1) = 100;
    }
    const Image out = ops::equalize(img);
    EXPECT_EQ(out.at(0, 0), 0);
    EXPECT_EQ(out.at(0, 1), 255);
}

TEST(Equalize, ConstantImageIsUnchanged) {
    const Image flat(5, 5, 3, 90);
    EXPECT_EQ(ops::equalize(flat), flat);
    EXPECT_EQ(ops::equalize(flat, ops::ColorMode::PerChannel), flat);
    EXPECT_EQ(ops::equalizationLut(Histogram{}), ops::identityLut());
}

TEST(Equalize, SpreadsLowContrastImage) {
    Image img(64, 4, 1);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 64; ++x) img.at(x, y) = static_cast<std::uint8_t>(100 + x * 40 / 63); // 100–140
    const Image out = ops::equalize(img);
    const auto [lo, hi] = minMax(out);
    EXPECT_EQ(lo, 0);
    EXPECT_EQ(hi, 255);
    // Monotonluk: tonların sırası korunur
    for (int x = 1; x < 64; ++x) EXPECT_LE(out.at(x - 1, 0), out.at(x, 0));
}

TEST(Equalize, LumaModeKeepsChannelDifferences) {
    Image img(16, 1, 3);
    for (int x = 0; x < 16; ++x) {
        img.at(x, 0, 0) = static_cast<std::uint8_t>(100 + x); // R
        img.at(x, 0, 1) = static_cast<std::uint8_t>(90 + x);  // G = R − 10
        img.at(x, 0, 2) = static_cast<std::uint8_t>(80 + x);  // B = R − 20
    }
    const Image out = ops::equalize(img, ops::ColorMode::Luma);
    for (int x = 0; x < 16; ++x) {
        const int r = out.at(x, 0, 0);
        const int g = out.at(x, 0, 1);
        const int b = out.at(x, 0, 2);
        if (r < 255 && b > 0) { // kırpılmayan piksellerde renk farkları aynen kalır
            EXPECT_EQ(r - g, 10) << "x=" << x;
            EXPECT_EQ(r - b, 20) << "x=" << x;
        }
    }
    EXPECT_NE(out, img);
}

TEST(AutoContrast, StretchesRangeToFull) {
    Image img(51, 1, 1);
    for (int x = 0; x <= 50; ++x) img.at(x, 0) = static_cast<std::uint8_t>(50 + 2 * x); // 50–150
    const Image out = ops::autoContrast(img);
    EXPECT_EQ(out.at(0, 0), 0);
    EXPECT_EQ(out.at(50, 0), 255);
    EXPECT_NEAR(out.at(25, 0), 127.5, 1.0); // orta ton ortada kalır
    const ops::ToneRange range = ops::toneRange(img);
    EXPECT_EQ(range.low, 50);
    EXPECT_EQ(range.high, 150);
}

TEST(AutoContrast, ClipIgnoresOutliers) {
    Image img(100, 1, 1, 110);
    for (int x = 0; x < 49; ++x) img.at(x, 0) = 100;
    img.at(98, 0) = 0;   // aykırı
    img.at(99, 0) = 255; // aykırı
    const Image plain = ops::autoContrast(img, 0.0);
    EXPECT_EQ(plain.at(0, 0), 100); // aykırı değerler aralığı zaten doldurduğu için değişmez
    const Image clipped = ops::autoContrast(img, 1.0);
    EXPECT_EQ(clipped.at(0, 0), 0);    // 100 → 0
    EXPECT_EQ(clipped.at(60, 0), 255); // 110 → 255
}

TEST(AutoContrast, ConstantAndColorBalance) {
    const Image flat(4, 4, 3, 77);
    EXPECT_EQ(ops::autoContrast(flat), flat);

    // Renkli: tüm kanallara aynı tablo → kanal sırası (R > G > B) korunur
    Image img(8, 1, 3);
    for (int x = 0; x < 8; ++x) {
        img.at(x, 0, 0) = static_cast<std::uint8_t>(120 + x);
        img.at(x, 0, 1) = static_cast<std::uint8_t>(110 + x);
        img.at(x, 0, 2) = static_cast<std::uint8_t>(100 + x);
    }
    const Image out = ops::autoContrast(img);
    for (int x = 0; x < 8; ++x) {
        EXPECT_GT(out.at(x, 0, 0), out.at(x, 0, 1));
        EXPECT_GT(out.at(x, 0, 1), out.at(x, 0, 2));
    }
    EXPECT_EQ(out.at(0, 0, 2), 0);   // en koyu (B, 100) → 0
    EXPECT_EQ(out.at(7, 0, 0), 255); // en açık (R, 127) → 255
}
