#pragma once
// imglib — temel görüntü tipi.
//
// BasicImage<T>: genişlik × yükseklik × kanal boyutlu piksel dizisi.
// Pikseller tek bir std::vector içinde, satır satır ve kanallar yan yana
// (RGBRGB…) tutulur. Kopyalama std::vector'den gelir; taşıma işlemleri
// kaynak nesneyi tutarlı biçimde "boş" bıraktığı için elle yazılmıştır.

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace imglib {

// Piksel tipi olarak yalnızca sayısal tipler (uint8_t, float, ...) kabul edilir.
template <class T>
concept PixelType = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

// Bozuk dosya başlıklarına ve kazara dev boyutlara karşı üst sınırlar:
// kenar başına 32768 piksel, toplam 2^29 eleman (8 bit RGB için ~180 megapiksel).
inline constexpr int kMaxDimension = 1 << 15;
inline constexpr std::size_t kMaxElements = std::size_t{1} << 29;

template <PixelType T>
class BasicImage {
public:
    using value_type = T;

    BasicImage() = default;

    // Geçersiz boyut / kanal sayısı → std::invalid_argument
    BasicImage(int width, int height, int channels, T fill = T{})
        : w_(checkedDimension(width)),
          h_(checkedDimension(height)),
          ch_(checkedChannels(channels)),
          px_(checkedSize(w_, h_, ch_), fill) {}

    BasicImage(const BasicImage&) = default;
    BasicImage& operator=(const BasicImage&) = default;

    // Taşınan nesne 0×0 boş görüntü olarak kalır (boyutlar ile piksel dizisi tutarlı).
    BasicImage(BasicImage&& other) noexcept
        : w_(std::exchange(other.w_, 0)),
          h_(std::exchange(other.h_, 0)),
          ch_(std::exchange(other.ch_, 0)),
          px_(std::move(other.px_)) {
        other.px_.clear();
    }

    BasicImage& operator=(BasicImage&& other) noexcept {
        if (this != &other) {
            w_ = std::exchange(other.w_, 0);
            h_ = std::exchange(other.h_, 0);
            ch_ = std::exchange(other.ch_, 0);
            px_ = std::move(other.px_);
            other.px_.clear();
        }
        return *this;
    }

    ~BasicImage() = default;

    [[nodiscard]] int width() const noexcept { return w_; }
    [[nodiscard]] int height() const noexcept { return h_; }
    [[nodiscard]] int channels() const noexcept { return ch_; }
    [[nodiscard]] bool empty() const noexcept { return px_.empty(); }

    // Piksel sayısı (w·h) ve toplam eleman sayısı (w·h·kanal).
    [[nodiscard]] std::size_t pixelCount() const noexcept {
        return static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_);
    }
    [[nodiscard]] std::size_t size() const noexcept { return px_.size(); }

    // Bir satırdaki eleman sayısı (w·kanal).
    [[nodiscard]] std::size_t rowSize() const noexcept {
        return static_cast<std::size_t>(w_) * static_cast<std::size_t>(ch_);
    }

    [[nodiscard]] bool contains(int x, int y) const noexcept {
        return x >= 0 && y >= 0 && x < w_ && y < h_;
    }

    // (x, y) pikselinin c kanalı. Debug derlemede sınır kontrolü yapılır.
    [[nodiscard]] T& at(int x, int y, int c = 0) noexcept { return px_[index(x, y, c)]; }
    [[nodiscard]] const T& at(int x, int y, int c = 0) const noexcept { return px_[index(x, y, c)]; }

    // y. satırın başlangıcı — sıcak döngülerde at() yerine bunu kullan.
    [[nodiscard]] T* row(int y) noexcept {
        assert(y >= 0 && y < h_);
        return px_.data() + static_cast<std::size_t>(y) * rowSize();
    }
    [[nodiscard]] const T* row(int y) const noexcept {
        assert(y >= 0 && y < h_);
        return px_.data() + static_cast<std::size_t>(y) * rowSize();
    }

    [[nodiscard]] T* data() noexcept { return px_.data(); }
    [[nodiscard]] const T* data() const noexcept { return px_.data(); }

    // STL algoritmalarıyla kullanım için (std::transform, range-for, ...)
    [[nodiscard]] auto begin() noexcept { return px_.begin(); }
    [[nodiscard]] auto end() noexcept { return px_.end(); }
    [[nodiscard]] auto begin() const noexcept { return px_.begin(); }
    [[nodiscard]] auto end() const noexcept { return px_.end(); }

    void fill(T value) { std::fill(px_.begin(), px_.end(), value); }

    // Aynı boyut ve kanal sayısına sahip mi?
    template <PixelType U>
    [[nodiscard]] bool sameShape(const BasicImage<U>& other) const noexcept {
        return w_ == other.width() && h_ == other.height() && ch_ == other.channels();
    }

    friend bool operator==(const BasicImage&, const BasicImage&) = default;

private:
    static int checkedDimension(int v) {
        if (v <= 0 || v > kMaxDimension)
            throw std::invalid_argument("imglib: görüntü boyutu 1-32768 aralığında olmalı");
        return v;
    }

    static int checkedChannels(int c) {
        if (c < 1 || c > 4) throw std::invalid_argument("imglib: kanal sayısı 1-4 aralığında olmalı");
        return c;
    }

    static std::size_t checkedSize(int w, int h, int c) {
        const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * static_cast<std::size_t>(c);
        if (n > kMaxElements) throw std::invalid_argument("imglib: görüntü çok büyük");
        return n;
    }

    [[nodiscard]] std::size_t index(int x, int y, int c) const noexcept {
        assert(contains(x, y) && c >= 0 && c < ch_);
        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x)) *
                   static_cast<std::size_t>(ch_) +
               static_cast<std::size_t>(c);
    }

    int w_ = 0;
    int h_ = 0;
    int ch_ = 0;
    std::vector<T> px_;
};

using Image = BasicImage<std::uint8_t>; // dış API: kanal başına 8 bit
using ImageF = BasicImage<float>;       // ara hesaplar (konvolüsyon, gradyan)

// Resim dışına taşan komşu pikseller nasıl okunur?
enum class BorderMode {
    Clamp,   // en yakın kenar pikseli:      aaa|abcd|ddd
    Reflect, // ayna, kenar tekrarlanmadan:  cb|abcd|cb
    Zero     // 0 kabul edilir
};

// i indeksini [0, n) aralığına kenar moduna göre taşır. Zero modunda aralık dışı → -1.
[[nodiscard]] constexpr int borderIndex(int i, int n, BorderMode mode) noexcept {
    if (i >= 0 && i < n) return i;
    switch (mode) {
    case BorderMode::Clamp:
        return i < 0 ? 0 : n - 1;
    case BorderMode::Reflect: {
        if (n == 1) return 0;
        const int period = 2 * n - 2;
        int m = i % period;
        if (m < 0) m += period;
        return m < n ? m : period - m;
    }
    case BorderMode::Zero:
        return -1;
    }
    return -1;
}

// double → [0, 255] aralığında yuvarlanmış bayt (NaN → 0).
[[nodiscard]] constexpr std::uint8_t saturateByte(double v) noexcept {
    if (!(v > 0.0)) return 0;
    if (v >= 255.0) return 255;
    return static_cast<std::uint8_t>(v + 0.5);
}

// double → T. Tam sayı tiplerinde yuvarlar ve tipin aralığına kırpar (NaN → en küçük değer);
// kayan noktalı tiplerde doğrudan çevirir. Şablon kodunda (resize, konvolüsyon) kullanılır.
template <PixelType T>
[[nodiscard]] constexpr T saturateCast(double v) noexcept {
    if constexpr (std::is_floating_point_v<T>) {
        return static_cast<T>(v);
    } else {
        constexpr double lo = static_cast<double>(std::numeric_limits<T>::min());
        constexpr double hi = static_cast<double>(std::numeric_limits<T>::max());
        if (!(v > lo)) return std::numeric_limits<T>::min();
        if (v >= hi) return std::numeric_limits<T>::max();
        return static_cast<T>(v >= 0.0 ? v + 0.5 : v - 0.5);
    }
}

// int → [0, 255] aralığına kırpılmış bayt.
[[nodiscard]] constexpr std::uint8_t clampByte(int v) noexcept {
    return static_cast<std::uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

// ITU-R BT.601 parlaklık (luma) ağırlıkları.
[[nodiscard]] constexpr double luminance(double r, double g, double b) noexcept {
    return 0.299 * r + 0.587 * g + 0.114 * b;
}

[[nodiscard]] inline ImageF toFloat(const Image& src) {
    if (src.empty()) return {};
    ImageF out(src.width(), src.height(), src.channels());
    std::transform(src.begin(), src.end(), out.begin(), [](std::uint8_t v) { return static_cast<float>(v); });
    return out;
}

[[nodiscard]] inline Image toByte(const ImageF& src) {
    if (src.empty()) return {};
    Image out(src.width(), src.height(), src.channels());
    std::transform(src.begin(), src.end(), out.begin(),
                   [](float v) { return saturateByte(static_cast<double>(v)); });
    return out;
}

// Boş görüntü gelirse işlem adıyla anlaşılır bir hata fırlatır.
template <PixelType T>
void requireNonEmpty(const BasicImage<T>& img, const char* operation) {
    if (img.empty()) throw std::invalid_argument(std::string("imglib::") + operation + ": boş görüntü");
}

} // namespace imglib
