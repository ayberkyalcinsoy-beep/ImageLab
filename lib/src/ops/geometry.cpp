// Geometrik dönüşümler. Hepsi yeni görüntü döndürür; girdi değişmez.
#include <imglib/ops/geometry.hpp>

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace imglib::ops {

template <PixelType T>
BasicImage<T> flipHorizontal(const BasicImage<T>& src) {
    requireNonEmpty(src, "flipHorizontal");
    BasicImage<T> dst(src.width(), src.height(), src.channels());
    const int w = src.width();
    const auto ch = static_cast<std::size_t>(src.channels());
    for (int y = 0; y < src.height(); ++y) {
        const T* s = src.row(y);
        T* d = dst.row(y);
        for (int x = 0; x < w; ++x)
            std::copy_n(s + static_cast<std::size_t>(w - 1 - x) * ch, ch, d + static_cast<std::size_t>(x) * ch);
    }
    return dst;
}

template <PixelType T>
BasicImage<T> flipVertical(const BasicImage<T>& src) {
    requireNonEmpty(src, "flipVertical");
    BasicImage<T> dst(src.width(), src.height(), src.channels());
    const int h = src.height();
    for (int y = 0; y < h; ++y) std::copy_n(src.row(h - 1 - y), src.rowSize(), dst.row(y));
    return dst;
}

template <PixelType T>
BasicImage<T> rotate90(const BasicImage<T>& src, int quarterTurns) {
    requireNonEmpty(src, "rotate90");
    const int q = ((quarterTurns % 4) + 4) % 4;
    if (q == 0) return src;
    if (q == 2) return flipVertical(flipHorizontal(src)); // 180° = iki eksende çevirme

    const int w = src.width();
    const int h = src.height();
    const auto ch = static_cast<std::size_t>(src.channels());
    BasicImage<T> dst(h, w, src.channels()); // genişlik ↔ yükseklik
    for (int y = 0; y < w; ++y) {
        T* d = dst.row(y);
        for (int x = 0; x < h; ++x) {
            // Saat yönünde (q = 1): hedef(x, y) = kaynak(y, h−1−x).  Tersine (q = 3): hedef(x, y) = kaynak(w−1−y, x).
            const int sx = (q == 1) ? y : w - 1 - y;
            const int sy = (q == 1) ? h - 1 - x : x;
            std::copy_n(src.row(sy) + static_cast<std::size_t>(sx) * ch, ch, d + static_cast<std::size_t>(x) * ch);
        }
    }
    return dst;
}

template <PixelType T>
BasicImage<T> crop(const BasicImage<T>& src, int x, int y, int width, int height) {
    requireNonEmpty(src, "crop");
    if (width <= 0 || height <= 0 || x < 0 || y < 0 || x > src.width() - width || y > src.height() - height)
        throw std::invalid_argument("crop: kırpma dikdörtgeni görüntünün dışına taşıyor");
    BasicImage<T> dst(width, height, src.channels());
    const std::size_t offset = static_cast<std::size_t>(x) * static_cast<std::size_t>(src.channels());
    for (int r = 0; r < height; ++r) std::copy_n(src.row(y + r) + offset, dst.rowSize(), dst.row(r));
    return dst;
}

template <PixelType T>
BasicImage<T> resize(const BasicImage<T>& src, int width, int height, Interp interp) {
    requireNonEmpty(src, "resize");
    BasicImage<T> dst(width, height, src.channels()); // geçersiz boyut → std::invalid_argument
    const auto ch = static_cast<std::size_t>(src.channels());
    const double scaleX = static_cast<double>(src.width()) / width;
    const double scaleY = static_cast<double>(src.height()) / height;

    if (interp == Interp::Nearest) {
        // Hedef pikselin merkezine en yakın kaynak pikseli.
        std::vector<std::size_t> offsetX(static_cast<std::size_t>(width));
        for (int x = 0; x < width; ++x)
            offsetX[static_cast<std::size_t>(x)] =
                static_cast<std::size_t>(std::min(static_cast<int>((x + 0.5) * scaleX), src.width() - 1)) * ch;
        for (int y = 0; y < height; ++y) {
            const T* s = src.row(std::min(static_cast<int>((y + 0.5) * scaleY), src.height() - 1));
            T* d = dst.row(y);
            for (int x = 0; x < width; ++x)
                std::copy_n(s + offsetX[static_cast<std::size_t>(x)], ch, d + static_cast<std::size_t>(x) * ch);
        }
        return dst;
    }

    // Bilineer: hedef pikselin merkezi kaynağa eşlenir → konum = (hedef + 0.5) · ölçek − 0.5.
    // Her sütun ve satır için iki komşu ve ağırlık bir kez hesaplanır ("tap" tabloları).
    struct Tap {
        std::size_t i0;
        std::size_t i1;
        double w;
    };
    const auto makeTaps = [](int count, int srcCount, double scale, std::size_t stride) {
        std::vector<Tap> taps(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) {
            const double pos = std::max(0.0, (i + 0.5) * scale - 0.5);
            const int i0 = std::min(static_cast<int>(pos), srcCount - 1);
            const int i1 = std::min(i0 + 1, srcCount - 1);
            taps[static_cast<std::size_t>(i)] = Tap{static_cast<std::size_t>(i0) * stride,
                                                    static_cast<std::size_t>(i1) * stride, pos - i0};
        }
        return taps;
    };
    const std::vector<Tap> tapsX = makeTaps(width, src.width(), scaleX, ch);
    const std::vector<Tap> tapsY = makeTaps(height, src.height(), scaleY, 1);

    for (int y = 0; y < height; ++y) {
        const Tap& ty = tapsY[static_cast<std::size_t>(y)];
        const T* r0 = src.row(static_cast<int>(ty.i0));
        const T* r1 = src.row(static_cast<int>(ty.i1));
        T* d = dst.row(y);
        for (int x = 0; x < width; ++x) {
            const Tap& tx = tapsX[static_cast<std::size_t>(x)];
            for (std::size_t c = 0; c < ch; ++c) {
                const double a = r0[tx.i0 + c];
                const double b = r0[tx.i1 + c];
                const double e = r1[tx.i0 + c];
                const double f = r1[tx.i1 + c];
                const double top = a + (b - a) * tx.w;
                const double bottom = e + (f - e) * tx.w;
                d[static_cast<std::size_t>(x) * ch + c] = saturateCast<T>(top + (bottom - top) * ty.w);
            }
        }
    }
    return dst;
}

// Açık örnekleme: kütüphane bu iki piksel tipi için derlenir.
template Image flipHorizontal(const Image&);
template ImageF flipHorizontal(const ImageF&);
template Image flipVertical(const Image&);
template ImageF flipVertical(const ImageF&);
template Image rotate90(const Image&, int);
template ImageF rotate90(const ImageF&, int);
template Image crop(const Image&, int, int, int, int);
template ImageF crop(const ImageF&, int, int, int, int);
template Image resize(const Image&, int, int, Interp);
template ImageF resize(const ImageF&, int, int, Interp);

} // namespace imglib::ops
