#include <imglib/parallel.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace imglib {
namespace {

std::atomic<int> gThreads{0}; // 0 = otomatik

// Bu iş parçacığı şu an bir parallelFor parçasını mı çalıştırıyor? İç içe çağrı sırayla çalışır:
// havuz zaten meşgul, beklemek kilitlenmeye yol açardı.
thread_local bool tInsideParallel = false;

// Bir parallelFor çağrısının ortak durumu. Parçalar sırayla dağıtılır: kim boşsa bir sonrakini alır.
struct Job {
    const std::function<void(int, int)>* fn = nullptr;
    int begin = 0;
    int count = 0; // toplam öğe
    int parts = 0;
    std::atomic<int> next{0};
    std::vector<std::exception_ptr> errors;

    [[nodiscard]] int bound(int i) const noexcept {
        return begin + static_cast<int>(static_cast<std::int64_t>(count) * i / parts);
    }

    void runParts() noexcept {
        for (int i = next.fetch_add(1, std::memory_order_relaxed); i < parts;
             i = next.fetch_add(1, std::memory_order_relaxed)) {
            try {
                (*fn)(bound(i), bound(i + 1));
            } catch (...) {
                errors[static_cast<std::size_t>(i)] = std::current_exception();
            }
        }
    }
};

// Kalıcı iş parçacığı havuzu. İşçiler bir kez açılır ve yeni iş gelene kadar uyur; her çağrıda iş
// parçacığı açıp kapatmanın maliyeti (16 iş parçacığında ~0,6 ms) yalnızca ilk kullanımda ödenir.
// Aynı anda tek iş yürür; başka bir iş parçacığı o sırada parallelFor çağırırsa kendi geçici
// iş parçacıklarını açar (eski yöntem), beklemez.
class Pool {
public:
    // false: havuz başka bir işle meşgul.
    bool run(Job& job) {
        std::unique_lock busy(busy_, std::try_to_lock);
        if (!busy.owns_lock()) return false;
        grow(job.parts - 1);
        {
            const std::lock_guard lock(mutex_);
            current_ = &job;
            ++generation_;
        }
        wake_.notify_all();
        tInsideParallel = true;
        job.runParts(); // çağıran da çalışır
        tInsideParallel = false;
        std::unique_lock lock(mutex_);
        // İşe bağlı işçi kalmadıysa bütün parçalar bitmiştir: dağıtılacak parça kalmadı, alınanlar da bitti.
        done_.wait(lock, [&] { return attached_ == 0; });
        current_ = nullptr;
        return true;
    }

private:
    void grow(int wanted) {
        while (static_cast<int>(workers_.size()) < wanted) workers_.emplace_back([this] { loop(); });
    }

    void loop() {
        tInsideParallel = true;
        std::uint64_t seen = 0;
        std::unique_lock lock(mutex_);
        for (;;) {
            wake_.wait(lock, [&] { return current_ != nullptr && generation_ != seen; });
            seen = generation_;
            Job* job = current_;
            ++attached_;
            lock.unlock();
            job->runParts();
            lock.lock();
            if (--attached_ == 0) done_.notify_one();
        }
    }

    std::mutex busy_;  // aynı anda tek iş
    std::mutex mutex_; // aşağıdaki alanlar
    std::condition_variable wake_;
    std::condition_variable done_;
    Job* current_ = nullptr;
    std::uint64_t generation_ = 0;
    int attached_ = 0; // şu an işe bağlı işçi sayısı
    std::vector<std::thread> workers_;
};

Pool& pool() {
    // Bilerek yıkılmaz: işçiler program bitene kadar uyur, statik nesnelerin yıkımı sırasında da
    // parallelFor güvenle çağrılabilir. Süreç kapanırken işletim sistemi iş parçacıklarını sonlandırır.
    static Pool* instance = new Pool;
    return *instance;
}

// Havuz meşgulken: her parça için geçici iş parçacığı (kapsam sonunda kendiliğinden birleşir).
void runWithTemporaryThreads(Job& job) {
    std::vector<std::jthread> workers;
    workers.reserve(static_cast<std::size_t>(job.parts - 1));
    for (int i = 1; i < job.parts; ++i)
        workers.emplace_back([&job] {
            tInsideParallel = true;
            job.runParts();
        });
    tInsideParallel = true;
    job.runParts();
    tInsideParallel = false;
}

} // namespace

void setThreadCount(int count) noexcept {
    gThreads.store(std::clamp(count, 0, 256), std::memory_order_relaxed);
}

int threadCount() noexcept {
    const int fixed = gThreads.load(std::memory_order_relaxed);
    if (fixed > 0) return fixed;
    const unsigned hw = std::thread::hardware_concurrency(); // bilinmiyorsa 0
    return hw == 0 ? 1 : static_cast<int>(std::min(hw, 64u));
}

int rowGrain(int width, int channels, double cost) noexcept {
    const double unit = cost > 0.0 ? cost : 1.0; // NaN ve ≤ 0 → 1
    const double perRow = std::max(1.0, static_cast<double>(std::max(width, 1)) * std::max(channels, 1) * unit);
    const double rows = std::ceil(32768.0 / perRow);
    return static_cast<int>(std::clamp(rows, 1.0, static_cast<double>(1 << 20)));
}

void parallelFor(int begin, int end, const std::function<void(int, int)>& fn, int grain) {
    const int n = end - begin;
    if (n <= 0) return;
    grain = std::max(1, grain);
    const int parts = tInsideParallel ? 1 : std::min(threadCount(), (n + grain - 1) / grain);
    if (parts <= 1) {
        fn(begin, end);
        return;
    }
    // i. parçanın sınırları: n öğe parts parçaya olabildiğince eşit dağılır. Bölünme yalnızca
    // parts'a bağlıdır; hangi parçayı hangi iş parçacığının çalıştırdığı sonucu değiştirmez.
    Job job;
    job.fn = &fn;
    job.begin = begin;
    job.count = n;
    job.parts = parts;
    job.errors.resize(static_cast<std::size_t>(parts));
    if (!pool().run(job)) runWithTemporaryThreads(job);
    for (const std::exception_ptr& e : job.errors)
        if (e) std::rethrow_exception(e);
}

} // namespace imglib
