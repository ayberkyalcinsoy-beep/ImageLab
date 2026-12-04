// Komşuluk işlemleri: çekirdek, konvolüsyon, bulanıklaştırma, medyan, keskinleştirme, kenar bulma.
#include <imglib/Kernel.hpp>
#include <imglib/ops/neighborhood.hpp>
#include <imglib/ops/point.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

using namespace imglib;

namespace {

constexpr BorderMode kAllBorders[] = {BorderMode::Clamp, BorderMode::Reflect, BorderMode::Zero};

Image noise(int w, int h, int ch, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> dist(0, 255);
    Image img(w, h, ch);
    for (auto& v : img) v = static_cast<std::uint8_t>(dist(rng));
    return img;
}

// 3×3 gri görüntü: 10 20 30 / 40 50 60 / 70 80 90
Image ninePixels() {
    Image img(3, 3, 1);
    for (int i = 0; i < 9; ++i) img.data()[i] = static_cast<std::uint8_t>(10 * (i + 1));
    return img;
}

int maxAbsDiff(const Image& a, const Image& b) {
    int worst = 0;
    for (std::size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::abs(int(a.data()[i]) - int(b.data()[i])));
    return worst;
}

float maxAbsDiff(const ImageF& a, const ImageF& b) {
    float worst = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::abs(a.data()[i] - b.data()[i]));
    return worst;
}

double mean(const Image& img) {
    double s = 0.0;
    for (auto v : img) s += v;
    return s / static_cast<double>(img.size());
}

double variance(const Image& img) {
    const double m = mean(img);
    double s = 0.0;
    for (auto v : img) s += (v - m) * (v - m);
    return s / static_cast<double>(img.size());
}

// Apaçık (yavaş) medyan: pencereyi topla, nth_element ile ortancayı bul. Hızlı sürüm buna karşı sınanır.
Image medianReference(const Image& src, int r, BorderMode mode) {
    Image dst(src.width(), src.height(), src.channels());
    std::vector<std::uint8_t> window;
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x)
            for (int c = 0; c < src.channels(); ++c) {
                window.clear();
                for (int j = -r; j <= r; ++j)
                    for (int i = -r; i <= r; ++i) {
                        const int sx = borderIndex(x + i, src.width(), mode);
                        const int sy = borderIndex(y + j, src.height(), mode);
                        window.push_back(sx < 0 || sy < 0 ? 0 : src.at(sx, sy, c));
                    }
                const auto mid = window.begin() + static_cast<std::ptrdiff_t>(window.size() / 2);
                std::nth_element(window.begin(), mid, window.end());
                dst.at(x, y, c) = *mid;
            }
    return dst;
}

} // namespace

// ---------------------------------------------------------------- Kernel

TEST(Kernel, ValidatesShape) {
    EXPECT_THROW(Kernel(2, 3, std::vector<float>(6)), std::invalid_argument); // çift kenar
    EXPECT_THROW(Kernel(3, 3, std::vector<float>(8)), std::invalid_argument); // eksik ağırlık
    EXPECT_THROW((Kernel{{1, 2, 3}, {1, 2}, {1, 2, 3}}), std::invalid_argument); // satırlar eşit değil
    EXPECT_THROW(Kernel(1, 1, {std::nanf("")}), std::invalid_argument);
    EXPECT_THROW((void)Kernel::box(-1), std::invalid_argument);

    const Kernel k{{1, 2, 1}, {2, 4, 2}, {1, 2, 1}};
    EXPECT_EQ(k.width(), 3);
    EXPECT_EQ(k.anchorX(), 1);
    EXPECT_FLOAT_EQ(k.at(1, 1), 4.0f);
    EXPECT_FLOAT_EQ(k.sum(), 16.0f);
    EXPECT_FLOAT_EQ(k.normalized().sum(), 1.0f);
    EXPECT_FLOAT_EQ(Kernel::box(2).sum(), 1.0f);
}

TEST(Kernel, GaussianIsNormalizedAndSymmetric) {
    for (double sigma : {0.3, 1.0, 2.5, 7.0}) {
        const std::vector<float> g = gaussianKernel1D(sigma);
        EXPECT_EQ(static_cast<int>(g.size()), 2 * gaussianRadius(sigma) + 1);
        float sum = 0.0f;
        for (float v : g) sum += v;
        EXPECT_NEAR(sum, 1.0f, 1e-5f) << "sigma=" << sigma;
        for (std::size_t i = 0; i < g.size(); ++i) EXPECT_FLOAT_EQ(g[i], g[g.size() - 1 - i]);
        EXPECT_TRUE(std::is_sorted(g.begin(), g.begin() + static_cast<std::ptrdiff_t>(g.size() / 2 + 1)));
    }
    EXPECT_EQ(gaussianRadius(1.0), 3);
    EXPECT_THROW((void)gaussianKernel1D(0.0), std::invalid_argument);
    EXPECT_THROW((void)gaussianKernel1D(-1.0), std::invalid_argument);
    EXPECT_THROW((void)gaussianKernel1D(1000.0), std::invalid_argument);
}

// ---------------------------------------------------------------- konvolüsyon

TEST(Convolve, IdentityKernelKeepsImage) {
    const Image img = noise(7, 5, 3, 1);
    for (BorderMode m : kAllBorders) EXPECT_EQ(ops::convolve(img, Kernel{{0, 0, 0}, {0, 1, 0}, {0, 0, 0}}, m), img);
}

TEST(Convolve, HandComputedBoxExample) {
    const ImageF out = ops::convolve(toFloat(ninePixels()), Kernel::box(1), BorderMode::Zero);
    EXPECT_NEAR(out.at(1, 1), 50.0f, 1e-4f);                      // 450 / 9
    EXPECT_NEAR(out.at(0, 0), (10 + 20 + 40 + 50) / 9.0f, 1e-4f); // köşe: dışarısı 0
    const ImageF clamped = ops::convolve(toFloat(ninePixels()), Kernel::box(1), BorderMode::Clamp);
    EXPECT_NEAR(clamped.at(0, 0), (4 * 10 + 2 * 20 + 2 * 40 + 50) / 9.0f, 1e-4f); // kenar pikselleri tekrarlanır
}

TEST(Convolve, KernelIsAppliedAsCorrelation) {
    // Ağırlık solda → çıktı(x) = girdi(x − 1): görüntü sağa kayar.
    const ImageF out = ops::convolve(toFloat(ninePixels()), Kernel{{0, 0, 0}, {1, 0, 0}, {0, 0, 0}}, BorderMode::Clamp);
    EXPECT_FLOAT_EQ(out.at(1, 1), 40.0f);
    EXPECT_FLOAT_EQ(out.at(0, 1), 40.0f); // clamp: solunda yine kendisi
}

TEST(Convolve, SeparableEqualsFull2D) {
    const Image img = noise(23, 17, 3, 2);
    const std::vector<float> g = gaussianKernel1D(1.7);
    for (BorderMode m : kAllBorders) {
        const ImageF a = ops::convolveSeparable(toFloat(img), g, g, m);
        const ImageF b = ops::convolve(toFloat(img), Kernel::outer(g, g), m);
        EXPECT_LT(maxAbsDiff(a, b), 1e-3f);
    }
    const std::vector<float> even(4, 0.25f);
    EXPECT_THROW((void)ops::convolveSeparable(toFloat(img), even, g), std::invalid_argument);
}

TEST(Convolve, AbsoluteAndOffset) {
    Image step(6, 1, 1);
    for (int x = 0; x < 6; ++x) step.at(x, 0) = x < 3 ? 200 : 0; // sağa doğru koyulaşır
    const Kernel derivative{{-1, 0, 1}};                          // 3×1
    EXPECT_EQ(ops::convolve(step, derivative).at(2, 0), 0);       // −200 → 0'a kırpılır
    EXPECT_EQ(ops::convolve(step, derivative, BorderMode::Clamp, 0.0, true).at(2, 0), 200);
    EXPECT_EQ(ops::convolve(step, derivative, BorderMode::Clamp, 128.0).at(0, 0), 128); // düz bölge
}

// ---------------------------------------------------------------- bulanıklaştırma

TEST(Blur, ConstantImageIsUnchanged) {
    const Image flat(9, 7, 3, 77);
    for (BorderMode m : {BorderMode::Clamp, BorderMode::Reflect}) {
        EXPECT_EQ(ops::boxBlur(flat, 3, m), flat);
        EXPECT_EQ(ops::gaussianBlur(flat, 2.0, m), flat);
        EXPECT_EQ(ops::median(flat, 2, m), flat);
    }
}

TEST(Blur, ZeroBorderDarkensEdges) {
    const Image flat(9, 9, 1, 180);
    const Image out = ops::boxBlur(flat, 1, BorderMode::Zero);
    EXPECT_EQ(out.at(4, 4), 180);
    EXPECT_EQ(out.at(0, 0), 80);  // 4 / 9 · 180
    EXPECT_EQ(out.at(4, 0), 120); // 6 / 9 · 180
}

TEST(Blur, BoxBlurMatchesDirectAverage) {
    const Image img = noise(13, 11, 3, 3);
    for (int r : {1, 2, 4, 9}) // 9: yarıçap görüntüden büyük
        for (BorderMode m : kAllBorders)
            EXPECT_LE(maxAbsDiff(ops::boxBlur(img, r, m), ops::convolve(img, Kernel::box(r), m)), 1) << "r=" << r;
    EXPECT_EQ(ops::boxBlur(img, 0), img);
    EXPECT_THROW((void)ops::boxBlur(img, -1), std::invalid_argument);
}

TEST(Blur, GaussianKeepsMeanAndReducesNoise) {
    const Image img = noise(40, 40, 1, 4);
    const Image out = ops::gaussianBlur(img, 2.0, BorderMode::Reflect);
    EXPECT_NEAR(mean(out), mean(img), 2.0);
    EXPECT_LT(variance(out), variance(img) / 10);
}

TEST(Median, MatchesReferenceImplementation) {
    const Image img = noise(19, 13, 3, 5);
    for (int r : {1, 2, 3})
        for (BorderMode m : kAllBorders) EXPECT_EQ(ops::median(img, r, m), medianReference(img, r, m)) << "r=" << r;
}

TEST(Median, RemovesSaltAndPepper) {
    Image img(20, 20, 1, 100);
    img.at(3, 3) = 0;
    img.at(10, 10) = 255;
    img.at(15, 4) = 255;
    img.at(0, 0) = 0; // köşede bile
    EXPECT_EQ(ops::median(img, 1), Image(20, 20, 1, 100));
}

TEST(Median, KeepsStepEdgeSharp) {
    // Bulanıklaştırma kenarı yayar, medyan korur.
    Image step(12, 5, 1);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 12; ++x) step.at(x, y) = x < 6 ? 30 : 220;
    EXPECT_EQ(ops::median(step, 2), step);
    EXPECT_NE(ops::boxBlur(step, 2), step);
}

// ---------------------------------------------------------------- keskinleştirme

TEST(Sharpen, ZeroAmountAndFlatImageAreUnchanged) {
    const Image img = noise(9, 9, 3, 6);
    EXPECT_EQ(ops::sharpen(img, 0.0), img);
    EXPECT_EQ(ops::unsharpMask(img, 1.5, 0.0), img);
    const Image flat(9, 9, 3, 90);
    EXPECT_EQ(ops::sharpen(flat, 2.0), flat);
    EXPECT_EQ(ops::unsharpMask(flat, 1.5, 2.0), flat);
    EXPECT_THROW((void)ops::sharpen(img, -1.0), std::invalid_argument);
}

TEST(Sharpen, IncreasesContrastAtEdge) {
    Image step(10, 3, 1);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 10; ++x) step.at(x, y) = x < 5 ? 50 : 150;
    const Image out = ops::sharpen(step, 1.0);
    EXPECT_LT(out.at(4, 1), 50);  // koyu taraf daha koyu
    EXPECT_GT(out.at(5, 1), 150); // açık taraf daha açık
    EXPECT_EQ(out.at(1, 1), 50);  // kenardan uzak: değişmez

    const Image unsharp = ops::unsharpMask(step, 1.0, 1.5);
    EXPECT_LT(unsharp.at(4, 1), 50);
    EXPECT_GT(unsharp.at(5, 1), 150);
}

TEST(Sharpen, UnsharpThresholdIgnoresSmallDetails) {
    Image img(16, 16, 1, 100);
    img.at(4, 4) = 102; // hafif gürültü
    img.at(9, 12) = 98;
    EXPECT_EQ(ops::unsharpMask(img, 1.0, 3.0, 5), img);
    EXPECT_NE(ops::unsharpMask(img, 1.0, 3.0, 0), img);
}

// ---------------------------------------------------------------- kenar bulma

TEST(Edges, FlatImageHasNoEdges) {
    const Image flat(12, 8, 3, 128);
    const Image black(12, 8, 1, 0);
    for (bool normalize : {false, true}) {
        EXPECT_EQ(ops::edges(flat, ops::EdgeOperator::Sobel, normalize), black);
        EXPECT_EQ(ops::edges(flat, ops::EdgeOperator::Prewitt, normalize), black);
        EXPECT_EQ(ops::laplacian(flat, false, normalize), black);
        EXPECT_EQ(ops::laplacian(flat, true, normalize), black);
    }
}

TEST(Edges, SobelRespondsToVerticalStep) {
    Image step(10, 6, 1);
    for (int y = 0; y < 6; ++y)
        for (int x = 0; x < 10; ++x) step.at(x, y) = x < 5 ? 0 : 200;
    const ops::Gradient g = ops::gradient(step, ops::EdgeOperator::Sobel);
    EXPECT_FLOAT_EQ(g.gx.at(4, 3), 800.0f); // (1 + 2 + 1) · (200 − 0), soldan sağa aydınlanıyor → pozitif
    EXPECT_FLOAT_EQ(g.gx.at(5, 3), 800.0f);
    EXPECT_FLOAT_EQ(g.gy.at(4, 3), 0.0f); // dikey değişim yok
    EXPECT_FLOAT_EQ(g.gx.at(1, 3), 0.0f); // kenardan uzak

    const ops::Gradient p = ops::gradient(step, ops::EdgeOperator::Prewitt);
    EXPECT_FLOAT_EQ(p.gx.at(4, 3), 600.0f); // (1 + 1 + 1) · 200

    const Image e = ops::edges(step, ops::EdgeOperator::Sobel, true);
    EXPECT_EQ(e.channels(), 1);
    EXPECT_EQ(e.at(4, 3), 255);
    EXPECT_EQ(e.at(1, 3), 0);
}

TEST(Edges, LaplacianIsZeroOnLinearRamp) {
    Image ramp(16, 8, 1);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 16; ++x) ramp.at(x, y) = static_cast<std::uint8_t>(10 * x);
    for (bool diagonals : {false, true}) {
        const Image out = ops::laplacian(ramp, diagonals, false);
        for (int x = 1; x < 15; ++x) EXPECT_EQ(out.at(x, 4), 0) << "x=" << x; // ikinci türev 0
    }
}

TEST(Edges, EmbossOfFlatImageIsMidGray) {
    EXPECT_EQ(ops::emboss(Image(6, 6, 3, 40), 2.0), Image(6, 6, 1, 128));
    EXPECT_THROW((void)ops::emboss(Image(2, 2, 1), 0.0), std::invalid_argument);
}

TEST(Edges, ToByteScaledNormalizes) {
    ImageF f(3, 1, 1);
    f.at(0, 0) = 0.0f;
    f.at(1, 0) = 40.0f;
    f.at(2, 0) = 100.0f;
    const Image n = ops::toByteScaled(f, true);
    EXPECT_EQ(n.at(2, 0), 255);
    EXPECT_EQ(n.at(1, 0), 102); // 40 · 255 / 100
    EXPECT_EQ(ops::toByteScaled(f, false).at(2, 0), 100);
}
