// BasicImage<T>, kenar modları, yardımcı dönüşümler ve piksel belleği önbelleği.
#include <imglib/Image.hpp>
#include <imglib/memory.hpp>
#include <imglib/parallel.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

using imglib::BorderMode;
using imglib::Image;
using imglib::ImageF;

TEST(Image, DefaultIsEmpty) {
    const Image img;
    EXPECT_TRUE(img.empty());
    EXPECT_EQ(img.width(), 0);
    EXPECT_EQ(img.height(), 0);
    EXPECT_EQ(img.channels(), 0);
    EXPECT_EQ(img.size(), 0u);
}

TEST(Image, ConstructFillAndSizes) {
    Image img(4, 3, 3, 7);
    EXPECT_FALSE(img.empty());
    EXPECT_EQ(img.pixelCount(), 12u);
    EXPECT_EQ(img.size(), 36u);
    EXPECT_EQ(img.rowSize(), 12u);
    for (auto v : img) EXPECT_EQ(v, 7);
    img.fill(200);
    EXPECT_EQ(img.at(3, 2, 2), 200);
}

TEST(Image, InvalidArgumentsThrow) {
    EXPECT_THROW((void)Image(0, 5, 1), std::invalid_argument);
    EXPECT_THROW((void)Image(5, -1, 1), std::invalid_argument);
    EXPECT_THROW((void)Image(5, 5, 0), std::invalid_argument);
    EXPECT_THROW((void)Image(5, 5, 5), std::invalid_argument);
    EXPECT_THROW((void)Image(imglib::kMaxDimension + 1, 1, 1), std::invalid_argument);
}

TEST(Image, LayoutIsInterleavedRowMajor) {
    Image img(3, 2, 3);
    img.at(1, 1, 2) = 42;
    // indeks = (y·w + x)·kanal + c = (1·3 + 1)·3 + 2 = 14
    EXPECT_EQ(img.data()[14], 42);
    EXPECT_EQ(img.row(1)[1 * 3 + 2], 42);
    EXPECT_TRUE(img.contains(2, 1));
    EXPECT_FALSE(img.contains(3, 0));
    EXPECT_FALSE(img.contains(0, -1));
}

TEST(Image, CopyIsDeep) {
    const Image a(2, 2, 1, 5);
    Image b = a;
    EXPECT_EQ(a, b);
    b.at(0, 0) = 6;
    EXPECT_NE(a, b);
    EXPECT_EQ(a.at(0, 0), 5);
}

TEST(Image, MoveLeavesSourceEmpty) {
    Image a(8, 4, 3, 1);
    Image b = std::move(a);
    EXPECT_EQ(b.width(), 8);
    EXPECT_TRUE(a.empty()); // taşınan nesne tutarlı biçimde boş kalmalı
    EXPECT_EQ(a.width(), 0);

    Image c;
    c = std::move(b);
    EXPECT_EQ(c.size(), 96u);
    EXPECT_TRUE(b.empty());
    EXPECT_EQ(b.channels(), 0);
}

TEST(Image, SameShapeAcrossPixelTypes) {
    const Image a(4, 4, 3);
    const ImageF f(4, 4, 3);
    EXPECT_TRUE(a.sameShape(f));
    EXPECT_FALSE(a.sameShape(Image(4, 4, 1)));
}

TEST(Image, RequireNonEmpty) {
    EXPECT_THROW(imglib::requireNonEmpty(Image{}, "test"), std::invalid_argument);
    EXPECT_NO_THROW(imglib::requireNonEmpty(Image(1, 1, 1), "test"));
}

TEST(Border, Clamp) {
    EXPECT_EQ(imglib::borderIndex(-3, 5, BorderMode::Clamp), 0);
    EXPECT_EQ(imglib::borderIndex(7, 5, BorderMode::Clamp), 4);
    EXPECT_EQ(imglib::borderIndex(2, 5, BorderMode::Clamp), 2);
}

TEST(Border, ReflectWithoutRepeatingEdge) {
    // n = 4:  2 1 | 0 1 2 3 | 2 1 0
    EXPECT_EQ(imglib::borderIndex(-1, 4, BorderMode::Reflect), 1);
    EXPECT_EQ(imglib::borderIndex(-2, 4, BorderMode::Reflect), 2);
    EXPECT_EQ(imglib::borderIndex(4, 4, BorderMode::Reflect), 2);
    EXPECT_EQ(imglib::borderIndex(5, 4, BorderMode::Reflect), 1);
    EXPECT_EQ(imglib::borderIndex(6, 4, BorderMode::Reflect), 0);
    EXPECT_EQ(imglib::borderIndex(-100, 1, BorderMode::Reflect), 0);
    for (int i = -50; i < 50; ++i) {
        const int r = imglib::borderIndex(i, 3, BorderMode::Reflect);
        EXPECT_GE(r, 0);
        EXPECT_LT(r, 3);
    }
}

TEST(Border, ZeroMarksOutside) {
    EXPECT_EQ(imglib::borderIndex(-1, 4, BorderMode::Zero), -1);
    EXPECT_EQ(imglib::borderIndex(4, 4, BorderMode::Zero), -1);
    EXPECT_EQ(imglib::borderIndex(3, 4, BorderMode::Zero), 3);
}

TEST(Saturate, ByteConversions) {
    EXPECT_EQ(imglib::saturateByte(-5.0), 0);
    EXPECT_EQ(imglib::saturateByte(0.49), 0);
    EXPECT_EQ(imglib::saturateByte(0.5), 1);
    EXPECT_EQ(imglib::saturateByte(254.6), 255);
    EXPECT_EQ(imglib::saturateByte(1e9), 255);
    EXPECT_EQ(imglib::saturateByte(std::numeric_limits<double>::quiet_NaN()), 0);
    EXPECT_EQ(imglib::clampByte(-1), 0);
    EXPECT_EQ(imglib::clampByte(300), 255);
    EXPECT_EQ(imglib::clampByte(128), 128);
}

TEST(Convert, FloatRoundTrip) {
    Image img(3, 1, 1);
    img.at(1, 0) = 128;
    img.at(2, 0) = 255;
    const ImageF f = imglib::toFloat(img);
    EXPECT_FLOAT_EQ(f.at(1, 0), 128.0f);
    EXPECT_EQ(imglib::toByte(f), img);
    EXPECT_EQ(imglib::toByte(ImageF(1, 1, 1, 300.0f)).at(0, 0), 255);
    EXPECT_TRUE(imglib::toFloat(Image{}).empty());
}

TEST(Luminance, Weights) {
    EXPECT_NEAR(imglib::luminance(255, 255, 255), 255.0, 1e-9);
    EXPECT_NEAR(imglib::luminance(255, 0, 0), 76.245, 1e-9);
}

TEST(Convert, LargeImageMatchesAcrossThreadCounts) {
    Image img(613, 457, 3); // satırlar iş parçacıklarına bölünür; sonuç sayıdan bağımsız olmalı
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            for (int c = 0; c < 3; ++c) img.at(x, y, c) = static_cast<std::uint8_t>((x * 7 + y * 13 + c * 91) & 255);
    imglib::setThreadCount(1);
    const ImageF one = imglib::toFloat(img);
    imglib::setThreadCount(8);
    const ImageF many = imglib::toFloat(img);
    imglib::setThreadCount(0);
    EXPECT_EQ(one, many);
    EXPECT_EQ(imglib::toByte(many), img);
}

// Serbest kalan büyük blok önbellekte bekler ve aynı boyutta yeni görüntüye yeniden verilir;
// yeni görüntü yine sıfırla (ya da verilen değerle) dolu başlar.
TEST(PixelMemory, LargeBlocksAreReusedAndStillZeroed) {
    imglib::releaseCachedPixels();
    const std::uint8_t* first = nullptr;
    {
        Image img(1024, 1024, 1); // 1 MB: önbelleğe girecek kadar büyük
        first = img.data();
        img.fill(7);
    }
    EXPECT_EQ(imglib::cachedPixelBytes(), 1024u * 1024u);
    const Image again(1024, 1024, 1);
    EXPECT_EQ(again.data(), first); // aynı blok
    EXPECT_TRUE(std::all_of(again.begin(), again.end(), [](std::uint8_t v) { return v == 0; }));
    EXPECT_EQ(imglib::cachedPixelBytes(), 0u);
    const Image filled(1024, 1024, 1, 9);
    EXPECT_EQ(filled.at(1023, 1023), 9);
    imglib::releaseCachedPixels();
}

TEST(PixelMemory, SmallBlocksAreNotCachedAndCacheIsBounded) {
    imglib::releaseCachedPixels();
    { const Image small(64, 64, 3); }
    EXPECT_EQ(imglib::cachedPixelBytes(), 0u);
    {
        std::vector<Image> many;
        for (int i = 0; i < 20; ++i) many.emplace_back(1024, 1024, 1); // 20 × 1 MB
    }
    EXPECT_EQ(imglib::cachedPixelBytes(), 16u * 1024u * 1024u); // en çok 16 blok bekler, eskiler geri verilir
    imglib::releaseCachedPixels();
    EXPECT_EQ(imglib::cachedPixelBytes(), 0u);
}

TEST(PixelMemory, CopiesAndMovesKeepPixels) {
    Image a(800, 600, 3, 5); // 1,4 MB
    a.at(799, 599, 2) = 200;
    const Image copy = a;
    EXPECT_EQ(copy, a);
    Image moved = std::move(a);
    EXPECT_TRUE(a.empty()); // NOLINT(bugprone-use-after-move): taşıma sonrası durum sözleşmenin parçası
    EXPECT_EQ(moved, copy);
    moved = copy;
    EXPECT_EQ(moved.at(799, 599, 2), 200);
}
