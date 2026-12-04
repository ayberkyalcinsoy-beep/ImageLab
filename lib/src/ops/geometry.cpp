// Geometrik dönüşümler. Hepsi yeni görüntü döndürür; girdi değişmez.
#include <imglib/ops/geometry.hpp>

#include <imglib/parallel.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace imglib::ops {

template <PixelType T>
BasicImage<T> flipHorizontal(const BasicImage<T>& src) {
    requireNonEmpty(src, "flipHorizontal");
    BasicImage<T> dst(src.width(), src.height(), src.channels());
    const int w = src.width();
    const auto ch = static_cast<std::size_t>(src.channels());
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const T* s = src.row(y);
                T* d = dst.row(y);
                for (int x = 0; x < w; ++x)
                    std::copy_n(s + static_cast<std::size_t>(w - 1 - x) * ch, ch, d + static_cast<std::size_t>(x) * ch);
            }
        },
        rowGrain(w, src.channels(), 0.25));
    return dst;
}

template <PixelType T>
BasicImage<T> flipVertical(const BasicImage<T>& src) {
    requireNonEmpty(src, "flipVertical");
    BasicImage<T> dst(src.width(), src.height(), src.channels());
    const int h = src.height();
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) std::copy_n(src.row(h - 1 - y), src.rowSize(), dst.row(y));
        },
        rowGrain(src.width(), src.channels(), 0.125));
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
    parallelFor(
        0, w,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                T* d = dst.row(y);
                for (int x = 0; x < h; ++x) {
                    // Saat yönünde (q = 1): hedef(x, y) = kaynak(y, h−1−x).  Tersine (q = 3): hedef(x, y) = kaynak(w−1−y, x).
                    const int sx = (q == 1) ? y : w - 1 - y;
                    const int sy = (q == 1) ? h - 1 - x : x;
                    std::copy_n(src.row(sy) + static_cast<std::size_t>(sx) * ch, ch, d + static_cast<std::size_t>(x) * ch);
                }
            }
        },
        rowGrain(h, src.channels(), 0.5));
    return dst;
}

template <PixelType T>
BasicImage<T> crop(const BasicImage<T>& src, int x, int y, int width, int height) {
    requireNonEmpty(src, "crop");
    if (width <= 0 || height <= 0 || x < 0 || y < 0 || x > src.width() - width || y > src.height() - height)
        throw std::invalid_argument("crop: kırpma dikdörtgeni görüntünün dışına taşıyor");
    BasicImage<T> dst(width, height, src.channels());
    const std::size_t offset = static_cast<std::size_t>(x) * static_cast<std::size_t>(src.channels());
    parallelFor(
        0, height,
        [&](int r0, int r1) {
            for (int r = r0; r < r1; ++r) std::copy_n(src.row(y + r) + offset, dst.rowSize(), dst.row(r));
        },
        rowGrain(width, src.channels(), 0.125));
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
        parallelFor(
            0, height,
            [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    const T* s = src.row(std::min(static_cast<int>((y + 0.5) * scaleY), src.height() - 1));
                    T* d = dst.row(y);
                    for (int x = 0; x < width; ++x)
                        std::copy_n(s + offsetX[static_cast<std::size_t>(x)], ch, d + static_cast<std::size_t>(x) * ch);
                }
            },
            rowGrain(width, src.channels(), 0.25)); // yalnızca kopyalama: ucuz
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

    // Her hedef satır yalnızca kendi iki kaynak satırını okur: satırlar iş parçacıklarına bölünür.
    parallelFor(
        0, height,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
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
        },
        rowGrain(width, src.channels()));
    return dst;
}

Image rotate(const Image& src, double degrees, bool expand, Interp interp, std::uint8_t background) {
    requireNonEmpty(src, "rotate");
    if (!std::isfinite(degrees)) throw std::invalid_argument("imglib::rotate: açı sonlu olmalı");
    // 90°'nin katlarında cos / sin tam 0 / ±1 olsun: kayan nokta artığı bir piksellik kaymaya yol açmasın.
    const auto snap = [](double v) {
        const double r = std::round(v);
        return std::abs(v - r) < 1e-12 ? r : v;
    };
    const double rad = std::fmod(degrees, 360.0) * std::numbers::pi / 180.0;
    const double c = snap(std::cos(rad));
    const double s = snap(std::sin(rad));
    const int w = src.width();
    const int h = src.height();
    const int ch = src.channels();
    const auto fit = [](double v) { return std::max(1, static_cast<int>(std::ceil(v - 1e-6))); };
    const int outW = expand ? fit(std::abs(w * c) + std::abs(h * s)) : w;
    const int outH = expand ? fit(std::abs(w * s) + std::abs(h * c)) : h;
    Image dst(outW, outH, ch); // çok büyükse std::invalid_argument

    // Arka plan pikseli: renk kanalları background, alfa (varsa) 0 = saydam.
    std::vector<std::uint8_t> bg(static_cast<std::size_t>(ch), background);
    if (colorChannels(ch) != ch) bg.back() = 0;
    const auto cc = static_cast<std::size_t>(ch);
    const auto pixel = [&](int x, int y) -> const std::uint8_t* {
        return (x < 0 || y < 0 || x >= w || y >= h) ? bg.data() : src.row(y) + static_cast<std::size_t>(x) * cc;
    };
    const double srcCx = w / 2.0;
    const double srcCy = h / 2.0;
    const double dstCx = outW / 2.0;
    const double dstCy = outH / 2.0;

    parallelFor(
        0, outH,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                std::uint8_t* d = dst.row(y);
                const double dy = y + 0.5 - dstCy;
                for (int x = 0; x < outW; ++x, d += cc) {
                    // Hedef piksel merkezini merkez etrafında −θ döndürüp kaynağa taşı (sürekli koordinat).
                    const double dx = x + 0.5 - dstCx;
                    const double sx = c * dx + s * dy + srcCx;
                    const double sy = -s * dx + c * dy + srcCy;
                    if (interp == Interp::Nearest) {
                        const std::uint8_t* p =
                            pixel(static_cast<int>(std::floor(sx)), static_cast<int>(std::floor(sy)));
                        std::copy_n(p, cc, d);
                        continue;
                    }
                    const double px = sx - 0.5; // piksel merkezleri tam sayılarda
                    const double py = sy - 0.5;
                    const double fx0 = std::floor(px);
                    const double fy0 = std::floor(py);
                    if (fx0 < -2.0 || fy0 < -2.0 || fx0 > w + 1.0 || fy0 > h + 1.0) { // tamamen dışarıda
                        std::copy_n(bg.data(), cc, d);
                        continue;
                    }
                    const int x0 = static_cast<int>(fx0);
                    const int y0i = static_cast<int>(fy0);
                    const double fx = px - fx0;
                    const double fy = py - fy0;
                    const std::uint8_t* a = pixel(x0, y0i);
                    const std::uint8_t* b = pixel(x0 + 1, y0i);
                    const std::uint8_t* e = pixel(x0, y0i + 1);
                    const std::uint8_t* f = pixel(x0 + 1, y0i + 1);
                    for (std::size_t k = 0; k < cc; ++k) {
                        const double top = a[k] + (b[k] - a[k]) * fx;
                        const double bottom = e[k] + (f[k] - e[k]) * fx;
                        d[k] = saturateByte(top + (bottom - top) * fy);
                    }
                }
            }
        },
        rowGrain(outW, ch, 2.0));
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
