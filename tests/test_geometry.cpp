// Geometrik dönüşümler.
#include <imglib/ops/geometry.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <stdexcept>

using imglib::Image;
using imglib::ImageF;
namespace ops = imglib::ops;

namespace {

// 3 × 2 gri görüntü, değer = 10·y + x:
//    0  1  2
//   10 11 12
Image small() {
    Image img(3, 2, 1);
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 3; ++x) img.at(x, y) = static_cast<std::uint8_t>(10 * y + x);
    return img;
}

} // namespace

TEST(Geometry, FlipHorizontal) {
    const Image f = ops::flipHorizontal(small());
    EXPECT_EQ(f.at(0, 0), 2);
    EXPECT_EQ(f.at(2, 1), 10);
    EXPECT_EQ(ops::flipHorizontal(f), small());
}

TEST(Geometry, FlipVertical) {
    const Image f = ops::flipVertical(small());
    EXPECT_EQ(f.at(0, 0), 10);
    EXPECT_EQ(f.at(2, 1), 2);
    EXPECT_EQ(ops::flipVertical(f), small());
}

TEST(Geometry, Rotate90Clockwise) {
    const Image r = ops::rotate90(small(), 1);
    ASSERT_EQ(r.width(), 2);
    ASSERT_EQ(r.height(), 3);
    // Saat yönünde: sol sütun (yukarıdan aşağı 0, 10) üst satıra sağdan sola dizilir.
    EXPECT_EQ(r.at(0, 0), 10);
    EXPECT_EQ(r.at(1, 0), 0);
    EXPECT_EQ(r.at(0, 2), 12);
    EXPECT_EQ(r.at(1, 2), 2);
}

TEST(Geometry, RotateCompositions) {
    const Image img = test::pattern(5, 3, 3);
    EXPECT_EQ(ops::rotate90(img, 4), img);
    EXPECT_EQ(ops::rotate90(ops::rotate90(img, 1), -1), img);
    EXPECT_EQ(ops::rotate90(ops::rotate90(img, 1), 1), ops::rotate90(img, 2));
    EXPECT_EQ(ops::rotate90(img, -1), ops::rotate90(img, 3));
    EXPECT_EQ(ops::rotate90(img, 2), ops::flipVertical(ops::flipHorizontal(img)));
}

TEST(Geometry, Crop) {
    const Image c = ops::crop(small(), 1, 0, 2, 2);
    ASSERT_EQ(c.width(), 2);
    ASSERT_EQ(c.height(), 2);
    EXPECT_EQ(c.at(0, 0), 1);
    EXPECT_EQ(c.at(1, 1), 12);
    EXPECT_EQ(ops::crop(small(), 0, 0, 3, 2), small());
    EXPECT_THROW((void)ops::crop(small(), 2, 0, 2, 1), std::invalid_argument);
    EXPECT_THROW((void)ops::crop(small(), -1, 0, 1, 1), std::invalid_argument);
    EXPECT_THROW((void)ops::crop(small(), 0, 0, 0, 1), std::invalid_argument);
}

TEST(Geometry, ResizeNearestUpscaleMakesBlocks) {
    Image img(2, 1, 1);
    img.at(0, 0) = 10;
    img.at(1, 0) = 200;
    const Image big = ops::resize(img, 4, 2, ops::Interp::Nearest);
    EXPECT_EQ(big.at(0, 0), 10);
    EXPECT_EQ(big.at(1, 1), 10);
    EXPECT_EQ(big.at(2, 0), 200);
    EXPECT_EQ(big.at(3, 1), 200);
}

TEST(Geometry, ResizeBilinear) {
    const Image img = test::pattern(7, 5, 3);
    EXPECT_EQ(ops::resize(img, 7, 5), img); // aynı boyut → aynı görüntü
    for (const auto v : ops::resize(Image(5, 5, 3, 90), 13, 8)) EXPECT_EQ(v, 90); // düz renk düz kalır

    Image row(4, 1, 1);
    row.at(1, 0) = 100;
    row.at(2, 0) = 200;
    row.at(3, 0) = 250;
    const Image half = ops::resize(row, 2, 1); // 2:1 küçültme → komşu çiftlerin ortalaması
    EXPECT_EQ(half.at(0, 0), 50);
    EXPECT_EQ(half.at(1, 0), 225);
}

TEST(Geometry, ResizeFloatImage) {
    ImageF f(2, 1, 1);
    f.at(1, 0) = 1.0f;
    const ImageF r = ops::resize(f, 4, 1);
    EXPECT_FLOAT_EQ(r.at(0, 0), 0.0f);
    EXPECT_FLOAT_EQ(r.at(1, 0), 0.25f);
    EXPECT_FLOAT_EQ(r.at(2, 0), 0.75f);
    EXPECT_FLOAT_EQ(r.at(3, 0), 1.0f);
}

TEST(Geometry, ResizeRejectsBadSizes) {
    EXPECT_THROW((void)ops::resize(small(), 0, 5), std::invalid_argument);
    EXPECT_THROW((void)ops::resize(Image{}, 5, 5), std::invalid_argument);
    EXPECT_THROW((void)ops::resize(small(), 30000, 30000), std::invalid_argument); // 2^29 eleman sınırı
}
