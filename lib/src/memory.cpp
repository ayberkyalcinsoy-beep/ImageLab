#include <imglib/memory.hpp>

#include <cstddef>
#include <mutex>
#include <new>
#include <vector>

namespace imglib {
namespace {

constexpr std::align_val_t kAlignment{64};          // önbellek satırı
constexpr std::size_t kMinCached = std::size_t{1} << 18;  // 256 KB altı: yığın zaten hızlı, saklanmaz
constexpr std::size_t kMaxCachedBytes = std::size_t{256} << 20; // toplam en çok 256 MB beklesin
constexpr std::size_t kMaxCachedBlocks = 16;

struct Block {
    void* data;
    std::size_t bytes;
};

struct Cache {
    std::mutex mutex;
    std::vector<Block> blocks; // en eski başta
    std::size_t bytes = 0;

    Cache() { blocks.reserve(kMaxCachedBlocks + 1); } // deallocate'te push_back yer ayırmasın
};

Cache& cache() {
    // Bilerek hiç yıkılmaz: statik ömürlü bir görüntü programın en sonunda da belleğini geri verebilsin.
    static Cache* instance = new Cache;
    return *instance;
}

void freeBlock(void* data) noexcept { ::operator delete(data, kAlignment); }

} // namespace

void* allocatePixels(std::size_t bytes) {
    if (bytes == 0) bytes = 1;
    if (bytes >= kMinCached) {
        Cache& c = cache();
        const std::lock_guard lock(c.mutex);
        for (std::size_t i = c.blocks.size(); i-- > 0;) { // en yeni blok önce: sayfaları büyük olasılıkla sıcak
            if (c.blocks[i].bytes != bytes) continue;
            void* data = c.blocks[i].data;
            c.bytes -= bytes;
            c.blocks.erase(c.blocks.begin() + static_cast<std::ptrdiff_t>(i));
            return data;
        }
    }
    return ::operator new(bytes, kAlignment);
}

void deallocatePixels(void* block, std::size_t bytes) noexcept {
    if (block == nullptr) return;
    if (bytes == 0) bytes = 1;
    if (bytes < kMinCached || bytes > kMaxCachedBytes) {
        freeBlock(block);
        return;
    }
    Cache& c = cache();
    const std::lock_guard lock(c.mutex);
    c.blocks.push_back({block, bytes}); // kapasite önceden ayrıldı: atmaz
    c.bytes += bytes;
    while (c.blocks.size() > kMaxCachedBlocks || c.bytes > kMaxCachedBytes) {
        freeBlock(c.blocks.front().data);
        c.bytes -= c.blocks.front().bytes;
        c.blocks.erase(c.blocks.begin());
    }
}

std::size_t cachedPixelBytes() noexcept {
    Cache& c = cache();
    const std::lock_guard lock(c.mutex);
    return c.bytes;
}

void releaseCachedPixels() noexcept {
    Cache& c = cache();
    const std::lock_guard lock(c.mutex);
    for (const Block& b : c.blocks) freeBlock(b.data);
    c.blocks.clear();
    c.bytes = 0;
}

} // namespace imglib
