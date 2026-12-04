// Çok çekirdekli işleme: parallelFor bölüşümü, istisna aktarımı ve sonuçların iş parçacığı sayısından
// bağımsız olması (her parça yalnızca kendi satırlarını yazar, sonuç bayt bayt aynı kalmalı).
#include <imglib/Kernel.hpp>
#include <imglib/ops/geometry.hpp>
#include <imglib/ops/histogram.hpp>
#include <imglib/ops/neighborhood.hpp>
#include <imglib/ops/point.hpp>
#include <imglib/parallel.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

using namespace imglib;

namespace {

// Test bitince iş parçacığı ayarını otomatiğe döndürür: öteki testler etkilenmesin.
class ThreadCountGuard {
public:
    explicit ThreadCountGuard(int count) { setThreadCount(count); }
    ~ThreadCountGuard() { setThreadCount(0); }
    ThreadCountGuard(const ThreadCountGuard&) = delete;
    ThreadCountGuard& operator=(const ThreadCountGuard&) = delete;
};

// İşlemi önce tek iş parçacığıyla, sonra 2, 3, 7 ve otomatik sayıyla çalıştırıp sonuçları karşılaştırır.
template <class Op>
void expectSameForAllThreadCounts(const char* what, Op&& op) {
    Image reference;
    {
        const ThreadCountGuard single(1);
        reference = op();
    }
    for (const int threads : {2, 3, 7, 0}) {
        const ThreadCountGuard guard(threads);
        const Image out = op();
        ASSERT_TRUE(out.sameShape(reference)) << what << ", " << threads << " iş parçacığı";
        EXPECT_TRUE(std::equal(out.begin(), out.end(), reference.begin()))
            << what << ", " << threads << " iş parçacığı";
    }
}

} // namespace

TEST(Parallel, ThreadCountSetting) {
    const ThreadCountGuard guard(3);
    EXPECT_EQ(threadCount(), 3);
    setThreadCount(0); // otomatik: donanımdaki çekirdek sayısı, en az 1
    EXPECT_GE(threadCount(), 1);
    setThreadCount(-4); // negatif → otomatik
    EXPECT_GE(threadCount(), 1);
    setThreadCount(100000); // üst sınır
    EXPECT_EQ(threadCount(), 256);
}

TEST(Parallel, CoversEveryIndexExactlyOnce) {
    for (const int threads : {1, 2, 5, 16}) {
        const ThreadCountGuard guard(threads);
        for (const int n : {0, 1, 2, 7, 100, 1001}) {
            for (const int grain : {1, 3, 64}) {
                std::vector<std::atomic<int>> hits(static_cast<std::size_t>(n));
                std::mutex mutex;
                std::vector<std::pair<int, int>> parts;
                parallelFor(
                    10, 10 + n,
                    [&](int begin, int end) {
                        {
                            const std::lock_guard lock(mutex);
                            parts.emplace_back(begin, end);
                        }
                        for (int i = begin; i < end; ++i) ++hits[static_cast<std::size_t>(i - 10)];
                    },
                    grain);
                for (int i = 0; i < n; ++i)
                    ASSERT_EQ(hits[static_cast<std::size_t>(i)].load(), 1)
                        << "öğe " << i << ", n=" << n << ", grain=" << grain << ", " << threads << " iş parçacığı";
                // Parça sayısı hem iş parçacığı sayısını hem n/grain'i aşmaz; boş parça çağrılmaz.
                const int limit = std::min(threads, (n + grain - 1) / grain);
                EXPECT_LE(static_cast<int>(parts.size()), std::max(limit, 1));
                for (const auto& [begin, end] : parts) EXPECT_LT(begin, end);
            }
        }
    }
}

TEST(Parallel, RethrowsAfterOtherPartsFinish) {
    const ThreadCountGuard guard(4); // 400 öğe → 4 parça: [0,100) [100,200) [200,300) [300,400)
    for (const int bad : {50, 250}) { // bozuk öğe birinci ya da üçüncü parçada
        std::atomic<int> done{0};
        EXPECT_THROW(parallelFor(0, 400,
                                 [&](int begin, int end) {
                                     if (begin <= bad && bad < end) throw std::runtime_error("bozuk parça");
                                     done += end - begin;
                                 }),
                     std::runtime_error);
        EXPECT_EQ(done.load(), 300) << "bozuk öğe " << bad; // öteki parçalar yine de tamamlandı
    }
}

TEST(Parallel, NestedCallsWork) {
    // Arayüz önizlemesi filtreleri zaten bir arka plan iş parçacığında çalıştırır: iç içe çağrı güvenli olmalı.
    const ThreadCountGuard guard(3);
    std::atomic<int> total{0};
    parallelFor(0, 6, [&](int b0, int b1) {
        for (int b = b0; b < b1; ++b)
            parallelFor(0, 50, [&](int i0, int i1) { total += i1 - i0; });
    });
    EXPECT_EQ(total.load(), 300);
}

TEST(Parallel, ManyCallsInARowReuseWorkers) {
    // Havuzdaki işçiler her çağrıda yeniden uyanır; hiçbir parça kaybolmamalı ya da iki kez çalışmamalı.
    const ThreadCountGuard guard(8);
    long long total = 0;
    std::mutex mutex;
    for (int call = 0; call < 2000; ++call)
        parallelFor(0, 64, [&](int b, int e) {
            const std::lock_guard lock(mutex);
            total += e - b;
        });
    EXPECT_EQ(total, 2000LL * 64);
}

TEST(Parallel, ConcurrentCallersFromSeveralThreads) {
    // Arayüzde önizleme ile uygulama aynı anda filtre çalıştırabilir: havuz meşgulken çağıran
    // geçici iş parçacıklarıyla devam eder, kimse beklemede kalmaz.
    const ThreadCountGuard guard(4);
    std::atomic<long long> total{0};
    {
        std::vector<std::jthread> callers;
        for (int t = 0; t < 4; ++t)
            callers.emplace_back([&] {
                for (int call = 0; call < 200; ++call)
                    parallelFor(0, 100, [&](int b, int e) { total += e - b; });
            });
    }
    EXPECT_EQ(total.load(), 4LL * 200 * 100);
}

TEST(Parallel, RowGrain) {
    EXPECT_EQ(rowGrain(32768, 1), 1);
    EXPECT_EQ(rowGrain(1024, 1), 32);
    EXPECT_EQ(rowGrain(1000, 3), 11);       // ⌈32768 / 3000⌉
    EXPECT_EQ(rowGrain(1000, 1, 0.5), 66);  // ucuz iş: parça büyür
    EXPECT_EQ(rowGrain(100, 1, 1000.0), 1); // ağır iş: her satır ayrı parça olabilir
    EXPECT_GE(rowGrain(1, 1), 1);
    EXPECT_GE(rowGrain(0, 0, -1.0), 1); // geçersiz girdi de en az 1 satır verir
}

TEST(Parallel, ResultsDoNotDependOnThreadCount) {
    const Image rgb = test::pattern(640, 480, 3);
    const Image rgba = test::pattern(320, 240, 4);
    const Image tall = test::pattern(2000, 100, 1); // parçalar yarıçaptan kısa: band başı doğru kurulmalı
    const Kernel sobelY{{-1, -2, -1}, {0, 0, 0}, {1, 2, 1}};
    const Kernel tall3x5{{1, 0, 1}, {2, 1, 2}, {0, 4, 0}, {2, 1, 2}, {1, 0, 1}};

    expectSameForAllThreadCounts("gaussianBlur", [&] { return ops::gaussianBlur(rgb, 2.5); });
    expectSameForAllThreadCounts("gaussianBlur/Zero", [&] { return ops::gaussianBlur(rgb, 1.2, BorderMode::Zero); });
    expectSameForAllThreadCounts("boxBlur/Reflect", [&] { return ops::boxBlur(rgb, 4, BorderMode::Reflect); });
    expectSameForAllThreadCounts("boxBlur/Zero", [&] { return ops::boxBlur(rgb, 7, BorderMode::Zero); });
    expectSameForAllThreadCounts("boxBlur/ince bant", [&] { return ops::boxBlur(tall, 40, BorderMode::Clamp); });
    expectSameForAllThreadCounts("median", [&] { return ops::median(rgb, 2); });
    expectSameForAllThreadCounts("median/Zero", [&] { return ops::median(rgb, 1, BorderMode::Zero); });
    expectSameForAllThreadCounts("convolve", [&] { return ops::convolve(rgb, sobelY, BorderMode::Clamp, 128.0); });
    expectSameForAllThreadCounts("convolve/5 satır", [&] { return ops::convolve(tall, tall3x5, BorderMode::Zero); });
    expectSameForAllThreadCounts("unsharpMask", [&] { return ops::unsharpMask(rgb, 1.5, 1.0); });
    expectSameForAllThreadCounts("edges", [&] { return ops::edges(rgb); });
    expectSameForAllThreadCounts("edges/ölçeksiz", [&] { return ops::edges(rgb, ops::EdgeOperator::Prewitt, false); });
    expectSameForAllThreadCounts("laplacian", [&] { return ops::laplacian(rgb, true, true); });
    expectSameForAllThreadCounts("sharpen", [&] { return ops::sharpen(rgb, 1.5); });
    expectSameForAllThreadCounts("grayscale", [&] { return ops::grayscale(rgb); });
    expectSameForAllThreadCounts("grayscale/alfa", [&] { return ops::grayscale(rgba); });
    expectSameForAllThreadCounts("sepia", [&] { return ops::sepia(rgb, 0.7); });
    expectSameForAllThreadCounts("equalize/parlaklık", [&] { return ops::equalize(rgb, ops::ColorMode::Luma); });
    expectSameForAllThreadCounts("equalize/kanal", [&] { return ops::equalize(rgba, ops::ColorMode::PerChannel); });
    expectSameForAllThreadCounts("flipHorizontal", [&] { return ops::flipHorizontal(rgba); });
    expectSameForAllThreadCounts("flipVertical", [&] { return ops::flipVertical(rgb); });
    expectSameForAllThreadCounts("rotate90", [&] { return ops::rotate90(rgb, 1); });
    expectSameForAllThreadCounts("rotate270", [&] { return ops::rotate90(tall, 3); });
    expectSameForAllThreadCounts("crop", [&] { return ops::crop(rgb, 13, 7, 400, 300); });
    expectSameForAllThreadCounts("invert/alfa", [&] { return ops::invert(rgba); });
    expectSameForAllThreadCounts("resize/bilineer", [&] { return ops::resize(rgb, 517, 311, ops::Interp::Bilinear); });
    expectSameForAllThreadCounts("resize/en yakın", [&] { return ops::resize(rgb, 1280, 960, ops::Interp::Nearest); });
}

TEST(Parallel, HistogramCountsEveryPixelOnce) {
    const Image rgb = test::pattern(777, 333, 3);
    Histogram reference{};
    for (int y = 0; y < rgb.height(); ++y)
        for (int x = 0; x < rgb.width(); ++x) ++reference[rgb.at(x, y, 1)];
    for (const int threads : {1, 3, 16}) {
        const ThreadCountGuard guard(threads);
        EXPECT_EQ(ops::histogram(rgb, 1), reference) << threads << " iş parçacığı";
    }
}

TEST(Parallel, LutKeepsAlpha) {
    const ThreadCountGuard guard(5);
    const Image src = test::pattern(300, 200, 4);
    const Image out = ops::invert(src);
    for (int y = 0; y < src.height(); y += 7)
        for (int x = 0; x < src.width(); x += 5) {
            for (int c = 0; c < 3; ++c) ASSERT_EQ(out.at(x, y, c), 255 - src.at(x, y, c));
            ASSERT_EQ(out.at(x, y, 3), src.at(x, y, 3));
        }
}
