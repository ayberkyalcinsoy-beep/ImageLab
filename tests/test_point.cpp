// Nokta işlemleri ve arama tabloları (LUT).
#include <imglib/ops/point.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <stdexcept>

using imglib::Image;
using imglib::Lut;
namespace ops = imglib::ops;

TEST(Point, GrayscaleUsesBt601Weights) {
    Image img(3, 1, 3);
    img.at(0, 0, 0) = 255; // kırmızı
    img.at(1, 0, 1) = 255; // yeşil
    img.at(2, 0, 0) = img.at(2, 0, 1) = img.at(2, 0, 2) = 255; // beyaz
    const Image g = ops::grayscale(img);
    ASSERT_EQ(g.channels(), 1);
    EXPECT_EQ(g.at(0, 0), 76);  // 0.299 · 255 = 76.2
    EXPECT_EQ(g.at(1, 0), 150); // 0.587 · 255 = 149.7
    EXPECT_EQ(g.at(2, 0), 255);
}

TEST(Point, GrayscaleOfGrayIsCopy) {
    const Image g(2, 2, 1, 77);
    EXPECT_EQ(ops::grayscale(g), g);
}

TEST(Point, ToRgbReplicatesGray) {
    const Image c = ops::toRgb(Image(1, 1, 1, 40));
    ASSERT_EQ(c.channels(), 3);
    EXPECT_EQ(c.at(0, 0, 0), 40);
    EXPECT_EQ(c.at(0, 0, 2), 40);
}

TEST(Point, InvertTwiceIsIdentity) {
    const Image img = test::pattern(9, 7, 3);
    EXPECT_EQ(ops::invert(ops::invert(img)), img);
    EXPECT_EQ(ops::invert(Image(1, 1, 1, 10)).at(0, 0), 245);
}

TEST(Point, AlphaChannelIsUntouched) {
    Image rgba(1, 1, 4);
    rgba.at(0, 0, 3) = 200;
    const Image out = ops::invert(rgba);
    EXPECT_EQ(out.at(0, 0, 0), 255);
    EXPECT_EQ(out.at(0, 0, 3), 200);
}

TEST(Point, BrightnessContrast) {
    const Image img = test::pattern(16, 16, 3);
    EXPECT_EQ(ops::brightnessContrast(img, 0, 1), img); // etkisiz değerler
    for (const auto v : ops::brightnessContrast(img, 300, 1)) EXPECT_EQ(v, 255);
    for (const auto v : ops::brightnessContrast(img, 0, 0)) EXPECT_EQ(v, 128); // kontrast 0 → orta gri
    EXPECT_EQ(ops::brightnessContrast(Image(1, 1, 1, 100), 20, 1).at(0, 0), 120);
    EXPECT_THROW((void)ops::brightnessContrastLut(0, -1), std::invalid_argument);
}

TEST(Point, Gamma) {
    const Image img = test::pattern(16, 16, 1);
    EXPECT_EQ(ops::gammaCorrection(img, 1.0), img);
    const Lut lut = ops::gammaLut(2.0);
    EXPECT_EQ(lut[0], 0);
    EXPECT_EQ(lut[255], 255);
    EXPECT_EQ(lut[64], 128); // 255 · √(64 / 255) = 127.75
    EXPECT_GT(ops::gammaLut(2.0)[100], 100); // γ > 1 aydınlatır
    EXPECT_LT(ops::gammaLut(0.5)[100], 100); // γ < 1 koyulaştırır
    EXPECT_THROW((void)ops::gammaLut(0.0), std::invalid_argument);
}

TEST(Point, ThresholdGivesBinaryGray) {
    Image img(4, 1, 1);
    img.at(1, 0) = 127;
    img.at(2, 0) = 128;
    img.at(3, 0) = 255;
    const Image t = ops::threshold(img, 128);
    ASSERT_EQ(t.channels(), 1);
    EXPECT_EQ(t.at(0, 0), 0);
    EXPECT_EQ(t.at(1, 0), 0);
    EXPECT_EQ(t.at(2, 0), 255);
    EXPECT_EQ(t.at(3, 0), 255);

    Image red(1, 1, 3); // renkli girdi önce griye çevrilir (kırmızı → 76)
    red.at(0, 0, 0) = 255;
    EXPECT_EQ(ops::threshold(red, 76).at(0, 0), 255);
    EXPECT_EQ(ops::threshold(red, 77).at(0, 0), 0);
}

TEST(Point, PosterizeLevels) {
    const Lut two = ops::posterizeLut(2);
    for (int v = 0; v < 256; ++v) EXPECT_TRUE(two[v] == 0 || two[v] == 255) << v;
    EXPECT_EQ(two[127], 0);
    EXPECT_EQ(two[128], 255);
    EXPECT_EQ(ops::posterizeLut(256), ops::identityLut());
    EXPECT_THROW((void)ops::posterizeLut(1), std::invalid_argument);
}

TEST(Point, SepiaAmount) {
    const Image s = ops::sepia(Image(1, 1, 3, 255), 1.0);
    EXPECT_EQ(s.at(0, 0, 0), 255);
    EXPECT_EQ(s.at(0, 0, 1), 255);
    EXPECT_EQ(s.at(0, 0, 2), 239); // 0.937 · 255
    const Image img = test::pattern(8, 8, 3);
    EXPECT_EQ(ops::sepia(img, 0.0), img);
    EXPECT_EQ(ops::sepia(Image(1, 1, 1, 100)).channels(), 3);
    EXPECT_THROW((void)ops::sepia(img, 1.5), std::invalid_argument);
}

TEST(Point, ApplyLut) {
    const Image img = test::pattern(5, 4, 3);
    EXPECT_EQ(ops::applyLut(img, ops::identityLut()), img);
    EXPECT_THROW((void)ops::applyLut(Image{}, ops::identityLut()), std::invalid_argument);
}
