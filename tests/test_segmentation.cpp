// Bölütleme: Otsu, uyarlamalı eşik, morfoloji (kaba kuvvet referansıyla), bağlı bileşenler, hazır zincirler.
#include <imglib/FilterRegistry.hpp>
#include <imglib/ops/effects.hpp>
#include <imglib/ops/histogram.hpp>
#include <imglib/ops/point.hpp>
#include <imglib/ops/segmentation.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>

using namespace imglib;
using namespace imglib::ops;

namespace {

Image noise(int w, int h, int ch, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> dist(0, 255);
    Image img(w, h, ch);
    for (auto& v : img) v = static_cast<std::uint8_t>(dist(rng));
    return img;
}

void fillRect(Image& img, int x0, int y0, int x1, int y1, std::uint8_t value = 255) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (int c = 0; c < img.channels(); ++c) img.at(x, y, c) = value;
}

void fillDisk(Image& img, double cx, double cy, double r, const std::array<std::uint8_t, 3>& color) {
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r)
                for (int c = 0; c < img.channels(); ++c) img.at(x, y, c) = color[static_cast<std::size_t>(c % 3)];
}

// Kaba kuvvet referansı: pencere (kare ya da disk) içindeki en küçük / en büyük, koordinatlar kenara kırpılır.
Image referenceExtreme(const Image& src, int r, MorphShape shape, bool takeMax) {
    Image dst(src.width(), src.height(), src.channels());
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x)
            for (int c = 0; c < src.channels(); ++c) {
                int best = takeMax ? 0 : 255;
                for (int dy = -r; dy <= r; ++dy)
                    for (int dx = -r; dx <= r; ++dx) {
                        if (shape == MorphShape::Disk && dx * dx + dy * dy > r * r + r) continue;
                        const int sx = std::clamp(x + dx, 0, src.width() - 1);
                        const int sy = std::clamp(y + dy, 0, src.height() - 1);
                        const int v = src.at(sx, sy, c);
                        best = takeMax ? std::max(best, v) : std::min(best, v);
                    }
                dst.at(x, y, c) = static_cast<std::uint8_t>(best);
            }
    return dst;
}

// Taşma dolgusuyla (BFS) bağlı bileşenler: satır taramasında ilk görülen piksel yeni numara alır.
std::vector<int> floodLabels(const Image& binary, bool eight) {
    const int w = binary.width();
    const int h = binary.height();
    std::vector<int> labels(static_cast<std::size_t>(w * h), 0);
    int next = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (binary.at(x, y, 0) == 0 || labels[static_cast<std::size_t>(y * w + x)] != 0) continue;
            ++next;
            std::deque<std::array<int, 2>> queue{{x, y}};
            labels[static_cast<std::size_t>(y * w + x)] = next;
            while (!queue.empty()) {
                const auto [px, py] = queue.front();
                queue.pop_front();
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        if ((dx == 0 && dy == 0) || (!eight && dx != 0 && dy != 0)) continue;
                        const int qx = px + dx;
                        const int qy = py + dy;
                        if (qx < 0 || qy < 0 || qx >= w || qy >= h || binary.at(qx, qy, 0) == 0) continue;
                        int& label = labels[static_cast<std::size_t>(qy * w + qx)];
                        if (label != 0) continue;
                        label = next;
                        queue.push_back({qx, qy});
                    }
            }
        }
    return labels;
}

int countMismatch(const Image& img, const std::vector<bool>& expectWhite) {
    int wrong = 0;
    for (std::size_t i = 0; i < img.size(); ++i) wrong += (img.data()[i] == 255) != expectWhite[i];
    return wrong;
}

// Gölgeli sayfa: zemin soldan sağa 70 → 230 aydınlanır, her 12 sütunda bir 2 sütunluk mürekkep çizgisi
// (zeminden 45 koyu). expectWhite: temiz taramada beyaz olması gereken pikseller.
Image shadedPage(int w, int h, std::vector<bool>* expectWhite) {
    Image page(w, h, 1);
    expectWhite->assign(static_cast<std::size_t>(w * h), true);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int paper = 70 + 160 * x / (w - 1);
            const bool ink = x % 12 < 2 && y > 4 && y < h - 5;
            page.at(x, y, 0) = static_cast<std::uint8_t>(ink ? paper - 45 : paper);
            (*expectWhite)[static_cast<std::size_t>(y * w + x)] = !ink;
        }
    return page;
}

const Filter& builtin(const char* id) {
    registerBuiltinFilters();
    return FilterRegistry::instance().get(id);
}

} // namespace

// ---------------------------------------------------------------- Otsu

TEST(Otsu, PicksTheMiddleOfAnEmptyGap) {
    Histogram h{};
    h[50] = 600;
    h[200] = 400;
    EXPECT_EQ(otsuLevel(h), 125); // 50 … 199 arası eşikler aynı varyansı verir: ortası (124) + 1
}

TEST(Otsu, SeparatesNoisyBimodalImage) {
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> dark(40, 80);
    std::uniform_int_distribution<int> bright(170, 220);
    Image img(64, 64, 1);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) img.at(x, y, 0) = static_cast<std::uint8_t>(x < 24 ? dark(rng) : bright(rng));
    const int level = otsuLevel(lumaHistogram(img));
    EXPECT_GT(level, 80);
    EXPECT_LE(level, 170);
    const Image binary = threshold(img, level);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) ASSERT_EQ(binary.at(x, y, 0), x < 24 ? 0 : 255) << x << "," << y;
}

TEST(Otsu, MaximizesBetweenClassVariance) {
    std::mt19937 rng(3);
    Histogram h{};
    for (auto& v : h) v = rng() % 1000;
    const auto variance = [&h](int t) { // [0, t) koyu, [t, 256) açık
        double w0 = 0.0, s0 = 0.0, w1 = 0.0, s1 = 0.0;
        for (int v = 0; v < 256; ++v) (v < t ? w0 : w1) += h[static_cast<std::size_t>(v)];
        for (int v = 0; v < 256; ++v) (v < t ? s0 : s1) += static_cast<double>(v) * h[static_cast<std::size_t>(v)];
        if (w0 == 0.0 || w1 == 0.0) return 0.0;
        const double d = s0 / w0 - s1 / w1;
        return w0 * w1 * d * d;
    };
    const double best = variance(otsuLevel(h));
    for (int t = 1; t < 256; ++t) EXPECT_LE(variance(t), best * (1.0 + 1e-12)) << "eşik " << t;
}

TEST(Otsu, SingleToneGives128) {
    Histogram one{};
    one[77] = 100;
    EXPECT_EQ(otsuLevel(one), 128);
    EXPECT_EQ(otsuLevel(Histogram{}), 128);
}

// ---------------------------------------------------------------- uyarlamalı eşik

TEST(AdaptiveThreshold, HandlesShadowThatBreaksGlobalThreshold) {
    std::vector<bool> white;
    const Image page = shadedPage(240, 60, &white);
    const Image adaptive = adaptiveThreshold(page, 8, 10);
    ASSERT_EQ(adaptive.channels(), 1);
    EXPECT_LT(countMismatch(adaptive, white), 240 * 60 / 100); // %1'den az hata
    const Image global = threshold(page, otsuLevel(lumaHistogram(page)));
    EXPECT_GT(countMismatch(global, white), 240 * 60 / 5); // tek eşik gölgeli yarıyı karartır
}

TEST(AdaptiveThreshold, RejectsBadArguments) {
    const Image img(8, 8, 1, 100);
    EXPECT_TRUE(adaptiveThreshold(img, 2, 5) == Image(8, 8, 1, 255)); // düz sayfa: hepsi beyaz
    EXPECT_THROW((void)adaptiveThreshold(img, 0, 5), std::invalid_argument);
    EXPECT_THROW((void)adaptiveThreshold(img, 3, std::nan("")), std::invalid_argument);
}

// ---------------------------------------------------------------- morfoloji

TEST(Morphology, MatchesBruteForceReference) {
    for (const MorphShape shape : {MorphShape::Square, MorphShape::Disk})
        for (const int r : {1, 2, 3, 5})
            for (const int ch : {1, 3}) {
                const Image src = noise(23, 17, ch, static_cast<unsigned>(11 + r + ch));
                const Image eroded = referenceExtreme(src, r, shape, false);
                const Image dilated = referenceExtreme(src, r, shape, true);
                const std::string what = (shape == MorphShape::Disk ? "disk r=" : "kare r=") + std::to_string(r) +
                                         " ch=" + std::to_string(ch);
                EXPECT_TRUE(morphology(src, MorphOp::Erode, r, shape) == eroded) << what;
                EXPECT_TRUE(morphology(src, MorphOp::Dilate, r, shape) == dilated) << what;
                EXPECT_TRUE(morphology(src, MorphOp::Open, r, shape) == referenceExtreme(eroded, r, shape, true)) << what;
                EXPECT_TRUE(morphology(src, MorphOp::Close, r, shape) == referenceExtreme(dilated, r, shape, false))
                    << what;
            }
}

TEST(Morphology, DualityAndAlpha) {
    const Image src = noise(31, 19, 1, 5);
    // Aşındırma = ters(genişletme(ters)): en küçük değer, tersin en büyüğünün tersidir.
    EXPECT_TRUE(morphology(src, MorphOp::Erode, 2, MorphShape::Disk) ==
                invert(morphology(invert(src), MorphOp::Dilate, 2, MorphShape::Disk)));
    const Image rgba = noise(20, 10, 4, 9);
    const Image out = morphology(rgba, MorphOp::Dilate, 2, MorphShape::Square);
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 20; ++x) ASSERT_EQ(out.at(x, y, 3), rgba.at(x, y, 3));
}

TEST(Morphology, OpeningRemovesSpecksAndKeepsBlocks) {
    Image img(40, 30, 1);
    fillRect(img, 5, 5, 20, 20); // 16 × 16 blok
    img.at(30, 10, 0) = 255;     // tek piksellik leke
    fillRect(img, 33, 20, 34, 21); // 2 × 2 leke
    const Image opened = morphology(img, MorphOp::Open, 2, MorphShape::Square);
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 40; ++x)
            ASSERT_EQ(opened.at(x, y, 0), (x >= 5 && x <= 20 && y >= 5 && y <= 20) ? 255 : 0) << x << "," << y;
}

TEST(Morphology, ClosingFillsSmallHoles) {
    Image img(30, 30, 1, 255);
    img.at(10, 10, 0) = 0;
    fillRect(img, 20, 20, 21, 21, 0);
    EXPECT_TRUE(morphology(img, MorphOp::Close, 1, MorphShape::Square) == Image(30, 30, 1, 255));
}

TEST(Morphology, RadiusZeroAndErrors) {
    const Image src = noise(5, 5, 1, 1);
    EXPECT_TRUE(morphology(src, MorphOp::Erode, 0) == src);
    EXPECT_THROW((void)morphology(src, MorphOp::Erode, -1), std::invalid_argument);
    EXPECT_THROW((void)morphology(src, MorphOp::Erode, kMaxMorphRadius + 1), std::invalid_argument);
    EXPECT_THROW((void)morphology(Image{}, MorphOp::Erode, 1), std::invalid_argument);
}

// ---------------------------------------------------------------- bağlı bileşenler

TEST(Components, CountsNumbersAndStats) {
    Image img(30, 20, 1);
    fillRect(img, 1, 1, 4, 3);   // A: 4 × 3
    fillRect(img, 10, 2, 12, 8); // B: 3 × 7
    img.at(20, 5, 0) = 255;      // C: çapraz değen iki piksel → 8 komşulukta tek, 4'te iki bileşen
    img.at(21, 6, 0) = 255;
    img.at(25, 15, 0) = 255; // D: tek piksel
    const Labeling eight = labelComponents(img, Connectivity::Eight);
    ASSERT_EQ(eight.count(), 4);
    EXPECT_EQ(labelComponents(img, Connectivity::Four).count(), 5);
    // Numaralar ilk piksel sırasıyla: A (1,1), B (10,2), C (20,5), D (25,15).
    EXPECT_EQ(eight.at(1, 1), 1);
    EXPECT_EQ(eight.at(12, 8), 2);
    EXPECT_EQ(eight.at(21, 6), 3);
    EXPECT_EQ(eight.at(25, 15), 4);
    EXPECT_EQ(eight.at(0, 0), 0);
    const ComponentStats& b = eight.components[1];
    EXPECT_EQ(b.area, 21);
    EXPECT_EQ(b.left, 10);
    EXPECT_EQ(b.right, 12);
    EXPECT_EQ(b.top, 2);
    EXPECT_EQ(b.bottom, 8);
    EXPECT_DOUBLE_EQ(b.cx, 11.0);
    EXPECT_DOUBLE_EQ(b.cy, 5.0);
    // En küçük alan 2: tek piksellik D zemine katılır, numaralar boşluksuz kalır.
    const Labeling big = labelComponents(img, Connectivity::Eight, 2);
    EXPECT_EQ(big.count(), 3);
    EXPECT_EQ(big.at(25, 15), 0);
    EXPECT_EQ(big.at(21, 6), 3);
}

TEST(Components, MergesBranchesThatMeetLater) {
    // Tarak: altı diş ayrı etiketle başlar, en alt satırda birleşir → tek bileşen.
    Image comb(11, 5, 1);
    for (int x = 0; x < 11; x += 2) fillRect(comb, x, 0, x, 3);
    fillRect(comb, 0, 4, 10, 4);
    const Labeling labels = labelComponents(comb, Connectivity::Four);
    ASSERT_EQ(labels.count(), 1);
    EXPECT_EQ(labels.components[0].area, 6 * 4 + 11);
}

TEST(Components, MatchesFloodFillOnRandomImages) {
    for (const unsigned seed : {1u, 2u, 3u, 4u}) {
        const Image binary = threshold(noise(41, 29, 1, seed), 140);
        for (const bool eight : {true, false}) {
            const Labeling labels = labelComponents(binary, eight ? Connectivity::Eight : Connectivity::Four);
            const std::vector<int> expected = floodLabels(binary, eight);
            EXPECT_EQ(labels.labels, expected) << "tohum " << seed << (eight ? ", 8 komşu" : ", 4 komşu");
            int area = 0;
            for (const ComponentStats& c : labels.components) area += c.area;
            EXPECT_EQ(area, static_cast<int>(std::count_if(expected.begin(), expected.end(), [](int v) { return v != 0; })));
        }
    }
}

TEST(Components, ColorsAndOverlay) {
    Image img(20, 10, 1);
    fillRect(img, 2, 2, 6, 6);
    fillRect(img, 12, 2, 16, 7);
    const Labeling labels = labelComponents(img);
    const Image colors = colorizeLabels(labels);
    ASSERT_EQ(colors.channels(), 3);
    EXPECT_EQ(colors.at(0, 0, 0) + colors.at(0, 0, 1) + colors.at(0, 0, 2), 0); // zemin siyah
    EXPECT_NE(labelColor(1), labelColor(2));
    for (int c = 0; c < 3; ++c) EXPECT_EQ(colors.at(3, 3, c), labelColor(1)[static_cast<std::size_t>(c)]);
    const Image over = overlayLabels(test::pattern(20, 10, 1), labels);
    EXPECT_EQ(over.channels(), 3);
    EXPECT_EQ(over.width(), 20);
    EXPECT_THROW((void)overlayLabels(test::pattern(21, 10, 3), labels), std::invalid_argument);
    EXPECT_THROW((void)labelComponents(img, Connectivity::Eight, -1), std::invalid_argument);
}

// ---------------------------------------------------------------- hazır zincirler

TEST(Presets, CountObjectsFindsEveryCoin) {
    // Koyu zeminde yedi açık "para", üstüne Gauss gürültüsü.
    Image table(320, 200, 3);
    fillRect(table, 0, 0, 319, 199, 45);
    for (const auto& [x, y] : std::vector<std::array<int, 2>>{{45, 55}, {120, 55}, {195, 55}, {270, 55},
                                                              {80, 140}, {160, 140}, {240, 140}})
        fillDisk(table, x, y, 22, {205, 170, 90});
    const Image noisy = addNoise(table, NoiseType::Gaussian, 12.0, 5);
    const Filter& count = builtin("count_objects");
    const FilterOutput out = count.run(noisy);
    EXPECT_NE(out.message.find("7 nesne bulundu"), std::string::npos) << out.message;
    EXPECT_NE(out.message.find("açık nesneler"), std::string::npos) << out.message;
    EXPECT_EQ(out.image.channels(), 3);
    // Açık zeminde koyu paralar: otomatik yön yine yedi bulur.
    const FilterOutput inverted = count.run(invert(noisy));
    EXPECT_NE(inverted.message.find("7 nesne bulundu"), std::string::npos) << inverted.message;
    EXPECT_NE(inverted.message.find("koyu nesneler"), std::string::npos) << inverted.message;
    // Yanlış yön seçilirse zemin tek büyük nesne olur.
    const FilterOutput wrong = count.run(noisy, {{"polarity", 2}});
    EXPECT_NE(wrong.message.find("1 nesne bulundu"), std::string::npos) << wrong.message;
}

TEST(Presets, OutputChoiceMeansTheSameInBothFilters) {
    // Tarif ve komut satırında output=0 her iki filtrede renkli etiketler (zemin siyah), output=1 girdinin
    // üzerinde (zemin girdiden). Varsayılanlar farklı: nesne saymada görüntü üzerinde, bileşenlerde etiketler.
    Image table(120, 80, 3);
    fillRect(table, 0, 0, 119, 79, 45);
    fillDisk(table, 35, 40, 15, {205, 170, 90});
    fillDisk(table, 85, 40, 15, {205, 170, 90});
    for (const char* id : {"count_objects", "components"}) {
        const Filter& f = builtin(id);
        EXPECT_EQ(f.run(table, {{"output", 0}}).image.at(2, 2, 0), 0) << id;
        EXPECT_EQ(f.run(table, {{"output", 1}}).image.at(2, 2, 0), 45) << id;
        EXPECT_NE(f.run(table, {{"output", 1}}).message.find("2 "), std::string::npos) << id;
    }
    EXPECT_EQ(builtin("count_objects").run(table).image.at(2, 2, 0), 45); // varsayılan: görüntü üzerinde
    EXPECT_EQ(builtin("components").run(table).image.at(2, 2, 0), 0);     // varsayılan: renkli etiketler
}

TEST(Presets, DocumentScanCleansShadow) {
    std::vector<bool> white;
    const Image page = toRgb(shadedPage(240, 60, &white));
    const Filter& scan = builtin("document_scan");
    const FilterOutput adaptive = scan.run(page, {{"sigma", 0.0}, {"radius", 8}, {"offset", 10}});
    ASSERT_EQ(adaptive.image.channels(), 1);
    EXPECT_LT(countMismatch(adaptive.image, white), 240 * 60 / 100);
    EXPECT_NE(adaptive.message.find("uyarlamalı"), std::string::npos) << adaptive.message;
    const FilterOutput otsu = scan.run(page, {{"method", 1}});
    EXPECT_NE(otsu.message.find("Otsu eşiği"), std::string::npos) << otsu.message;
}
