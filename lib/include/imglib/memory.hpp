#pragma once
// imglib — piksel belleği.
//
// Büyük bir bloğu işletim sisteminden yeni almak pahalıdır: Windows ve Linux sayfaları ilk yazışta
// tek tek bağlar (sayfa hatası), bu da çok çekirdekle hızlanmaz. 1920 × 1080 RGB bir float ara görüntüye
// (25 MB) ilk yazış, aynı belleğe ikinci yazıştan 4–6 kat yavaştır. Filtreler her adımda aynı boyutta
// yeni görüntüler ayırıp eskilerini bıraktığından, serbest kalan büyük bloklar küçük bir önbellekte
// bekletilir ve aynı boyutta yeni bir istek gelince yeniden verilir. Önbellek sınırlıdır (blok sayısı
// ve toplam bayt); sınır aşılınca en eski blok sisteme geri verilir. İş parçacığı güvenlidir.
//
// BasicImage pikselleri bu ayırıcıyla tutar; davranış std::allocator ile aynıdır (yeni görüntü yine
// sıfırla ya da verilen değerle doldurulur), yalnızca bellek yeniden kullanılır.

#include <cstddef>
#include <limits>
#include <new>

namespace imglib {

// bytes uzunluğunda, 64 bayta hizalı blok. Büyük bloklar önce önbellekten aranır. Yetmezse std::bad_alloc.
[[nodiscard]] void* allocatePixels(std::size_t bytes);
// allocatePixels'tan alınan bloğu aynı uzunlukla geri verir.
void deallocatePixels(void* block, std::size_t bytes) noexcept;

// Önbellekte bekleyen boş bloklar (bayt) ve hepsini sisteme geri verme.
[[nodiscard]] std::size_t cachedPixelBytes() noexcept;
void releaseCachedPixels() noexcept;

// std::vector için durumsuz ayırıcı: bütün örnekler eşittir, taşıma ve takas bedavadır.
template <class T>
struct PixelAllocator {
    using value_type = T;

    PixelAllocator() noexcept = default;
    template <class U>
    PixelAllocator(const PixelAllocator<U>&) noexcept {} // NOLINT: vector'ün yeniden bağlaması için örtük

    [[nodiscard]] T* allocate(std::size_t n) {
        if (n > std::numeric_limits<std::size_t>::max() / sizeof(T)) throw std::bad_array_new_length();
        return static_cast<T*>(allocatePixels(n * sizeof(T)));
    }
    void deallocate(T* p, std::size_t n) noexcept { deallocatePixels(p, n * sizeof(T)); }

    template <class U>
    friend bool operator==(const PixelAllocator&, const PixelAllocator<U>&) noexcept {
        return true;
    }
};

} // namespace imglib
