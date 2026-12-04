#include <imglib/ops/neighborhood.hpp>

#include <imglib/ops/point.hpp>
#include <imglib/parallel.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace imglib::ops {
namespace {

// i ∈ [−r, n + r) için kaynak indeksi; tablo[i + r]. Zero modunda görüntü dışı → −1.
// Kenar kararını iç döngüden çıkarır: döngü yalnızca tablodan okur.
std::vector<int> borderTable(int n, int r, BorderMode mode) {
    std::vector<int> t(static_cast<std::size_t>(n + 2 * r));
    for (int i = -r; i < n + r; ++i) t[static_cast<std::size_t>(i + r)] = borderIndex(i, n, mode);
    return t;
}

void checkTaps(std::span<const float> k, const char* what) {
    if (k.empty() || k.size() % 2 == 0 || k.size() > static_cast<std::size_t>(kMaxKernelSide))
        throw std::invalid_argument(std::string("imglib::convolveSeparable: ") + what +
                                    " çekirdeğinin uzunluğu tek sayı olmalı");
}

void checkAmount(double amount, const char* operation) {
    if (!(amount >= 0.0) || !std::isfinite(amount))
        throw std::invalid_argument(std::string("imglib::") + operation + ": miktar 0 ya da pozitif olmalı");
}

// Satırın kenarları genişletilmiş float kopyası: out[t·ch + c] = src(xs[t], c), Zero modunda dışarısı 0.
// Böylece iç döngüde kenar kontrolü kalmaz ve bellek düz okunur (derleyici SIMD ile vektörleştirebilir).
template <PixelType In>
void padRow(const In* s, const std::vector<int>& xs, int ch, float* out) {
    for (std::size_t t = 0; t < xs.size(); ++t) {
        const int sx = xs[t];
        for (int c = 0; c < ch; ++c) out[t * ch + c] = sx < 0 ? 0.0f : static_cast<float>(s[sx * ch + c]);
    }
}

// Yatay geçiş: her satır 1B çekirdekle süzülür (In → float).
// Çekirdeğin her ağırlığı için bütün satır tek seferde toplanır: d[e] += k[i] · padded[e + i·ch].
// Satırlar birbirinden bağımsız: iş parçacıklarına bölünür (her parçanın kendi arabelleği var).
template <PixelType In>
ImageF horizontalPass(const BasicImage<In>& src, std::span<const float> k, BorderMode border) {
    const int ch = src.channels();
    const int taps = static_cast<int>(k.size());
    const std::vector<int> xs = borderTable(src.width(), taps / 2, border);
    const std::size_t len = src.rowSize();
    ImageF dst(src.width(), src.height(), ch); // sıfırla başlar
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            std::vector<float> padded(xs.size() * static_cast<std::size_t>(ch));
            for (int y = y0; y < y1; ++y) {
                padRow(src.row(y), xs, ch, padded.data());
                float* d = dst.row(y);
                for (int i = 0; i < taps; ++i) {
                    const float weight = k[i];
                    const float* p = padded.data() + static_cast<std::size_t>(i * ch);
                    for (std::size_t e = 0; e < len; ++e) d[e] += weight * p[e];
                }
            }
        },
        rowGrain(src.width(), ch));
    return dst;
}

// Dikey geçiş: her çıktı satırı, komşu satırların ağırlıklı toplamıdır (float → Out).
// Satırlar bütün hâlinde toplandığı için bellek sırayla okunur (önbellek dostu).
template <PixelType Out>
BasicImage<Out> verticalPass(const ImageF& src, std::span<const float> k, BorderMode border) {
    const int h = src.height();
    const int taps = static_cast<int>(k.size());
    const std::vector<int> ys = borderTable(h, taps / 2, border);
    const std::size_t len = src.rowSize();
    BasicImage<Out> dst(src.width(), h, src.channels());
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            std::vector<float> acc(len);
            for (int y = y0; y < y1; ++y) {
                std::fill(acc.begin(), acc.end(), 0.0f);
                for (int j = 0; j < taps; ++j) {
                    const int sy = ys[y + j];
                    if (sy < 0) continue;
                    const float weight = k[j];
                    const float* s = src.row(sy);
                    for (std::size_t i = 0; i < len; ++i) acc[i] += weight * s[i];
                }
                Out* d = dst.row(y);
                for (std::size_t i = 0; i < len; ++i) d[i] = saturateCast<Out>(static_cast<double>(acc[i]));
            }
        },
        rowGrain(src.width(), src.channels()));
    return dst;
}

// Aynı boyutta iki görüntüde satır satır, eleman başına d = fn(s) (çok çekirdekte).
template <PixelType In, PixelType Out, class Fn>
void mapRows(const BasicImage<In>& src, BasicImage<Out>& dst, Fn fn) {
    const std::size_t len = src.rowSize();
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const In* s = src.row(y);
                Out* d = dst.row(y);
                for (std::size_t i = 0; i < len; ++i) d[i] = fn(s[i]);
            }
        },
        rowGrain(src.width(), src.channels(), 0.25));
}

// Tek kanallı float görüntü (renkliyse önce griye çevrilir).
ImageF grayFloat(const Image& src) {
    return src.channels() == 1 ? toFloat(src) : toFloat(grayscale(src));
}

} // namespace

// ---------------------------------------------------------------- konvolüsyon

ImageF convolve(const ImageF& src, const Kernel& k, BorderMode border) {
    requireNonEmpty(src, "convolve");
    const int h = src.height();
    const int ch = src.channels();
    const int kh = k.height();
    const std::vector<int> xs = borderTable(src.width(), k.anchorX(), border);
    const std::vector<int> ys = borderTable(h, k.anchorY(), border);
    const std::size_t len = src.rowSize();
    const std::size_t paddedLen = xs.size() * static_cast<std::size_t>(ch);

    // Kenarı genişletilmiş satırlar kh satırlık halka arabellekte tutulur: sanal satır v (= y + j) yuva
    // v mod kh'ye bir kez yazılır. Sonra her ağırlık için bütün satır düz bellek üzerinde çarpılıp toplanır
    // (iç döngüde kenar kontrolü yok, ek bellek görüntü boyutundan bağımsız). Her iş parçacığı kendi satır
    // bandını kendi halkasıyla işler.
    ImageF dst(src.width(), h, ch); // sıfırla başlar
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            std::vector<float> ring(paddedLen * static_cast<std::size_t>(kh));
            const auto slot = [&](int v) { return ring.data() + static_cast<std::size_t>(v % kh) * paddedLen; };
            const auto load = [&](int v) {
                if (ys[v] >= 0) padRow(src.row(ys[v]), xs, ch, slot(v));
            };
            for (int v = y0; v < y0 + kh - 1; ++v) load(v);
            for (int y = y0; y < y1; ++y) {
                load(y + kh - 1); // pencereye alttan giren satır
                float* d = dst.row(y);
                for (int j = 0; j < kh; ++j) {
                    if (ys[y + j] < 0) continue; // Zero modunda görüntü dışı satır
                    const float* prow = slot(y + j);
                    for (int i = 0; i < k.width(); ++i) {
                        const float weight = k.at(i, j);
                        if (weight == 0.0f) continue; // seyrek çekirdeklerde (Laplace, keskinleştirme) boşa geçiş yapma
                        const float* p = prow + static_cast<std::size_t>(i * ch);
                        for (std::size_t e = 0; e < len; ++e) d[e] += weight * p[e];
                    }
                }
            }
        },
        rowGrain(src.width(), ch));
    return dst;
}

Image convolve(const Image& src, const Kernel& k, BorderMode border, double offset, bool absolute) {
    requireNonEmpty(src, "convolve");
    const ImageF response = convolve(toFloat(src), k, border);
    Image dst(src.width(), src.height(), src.channels());
    mapRows(response, dst, [offset, absolute](float v) {
        const double x = absolute ? std::abs(static_cast<double>(v)) : static_cast<double>(v);
        return saturateByte(x + offset);
    });
    return dst;
}

ImageF convolveSeparable(const ImageF& src, std::span<const float> row, std::span<const float> column,
                         BorderMode border) {
    requireNonEmpty(src, "convolveSeparable");
    checkTaps(row, "satır");
    checkTaps(column, "sütun");
    return verticalPass<float>(horizontalPass(src, row, border), column, border);
}

// ---------------------------------------------------------------- bulanıklaştırma

Image boxBlur(const Image& src, int radius, BorderMode border) {
    requireNonEmpty(src, "boxBlur");
    if (radius < 0 || radius > kMaxBlurRadius)
        throw std::invalid_argument("imglib::boxBlur: yarıçap 0–" + std::to_string(kMaxBlurRadius) +
                                    " aralığında olmalı");
    if (radius == 0) return src;
    const int w = src.width();
    const int h = src.height();
    const int ch = src.channels();
    const int r = radius;
    const std::size_t len = src.rowSize();

    const int grain = rowGrain(w, ch);

    // 1) Yatay kayan toplam: pencere bir adım kayınca sağdan giren değer eklenir, soldan çıkan çıkarılır.
    const std::vector<int> xs = borderTable(w, r, border);
    std::vector<std::uint32_t> sums(len * static_cast<std::size_t>(h));
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* s = src.row(y);
                std::uint32_t* d = sums.data() + static_cast<std::size_t>(y) * len;
                for (int c = 0; c < ch; ++c) {
                    const auto value = [&](int t) -> std::uint32_t { // t ∈ [−r, w + r)
                        const int sx = xs[t + r];
                        return sx < 0 ? 0u : s[sx * ch + c];
                    };
                    std::uint32_t sum = 0;
                    for (int t = -r; t <= r; ++t) sum += value(t);
                    for (int x = 0; x < w; ++x) {
                        d[x * ch + c] = sum;
                        if (x + 1 < w) {
                            sum += value(x + r + 1);
                            sum -= value(x - r);
                        }
                    }
                }
            }
        },
        grain);

    // 2) Dikey kayan toplam: aynı fikir, satırlar üzerinde. Her iş parçacığı kendi satır bandının
    //    başında pencereyi baştan toplar, sonra band boyunca kaydırır.
    const std::vector<int> ys = borderTable(h, r, border);
    const auto area = static_cast<std::uint32_t>((2 * r + 1) * (2 * r + 1));
    Image dst(w, h, ch);
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            std::vector<std::uint32_t> acc(len, 0);
            const auto addRow = [&](int t, bool subtract) {
                const int sy = ys[t + r];
                if (sy < 0) return;
                const std::uint32_t* p = sums.data() + static_cast<std::size_t>(sy) * len;
                if (subtract)
                    for (std::size_t i = 0; i < len; ++i) acc[i] -= p[i];
                else
                    for (std::size_t i = 0; i < len; ++i) acc[i] += p[i];
            };
            for (int t = y0 - r; t <= y0 + r; ++t) addRow(t, false);
            for (int y = y0; y < y1; ++y) {
                std::uint8_t* d = dst.row(y);
                for (std::size_t i = 0; i < len; ++i) d[i] = static_cast<std::uint8_t>((acc[i] + area / 2) / area);
                if (y + 1 < y1) {
                    addRow(y + r + 1, false); // önce ekle, sonra çıkar: işaretsiz toplam hiç eksiye düşmez
                    addRow(y - r, true);
                }
            }
        },
        grain);
    return dst;
}

Image gaussianBlur(const Image& src, double sigma, BorderMode border) {
    requireNonEmpty(src, "gaussianBlur");
    const std::vector<float> k = gaussianKernel1D(sigma);
    return verticalPass<std::uint8_t>(horizontalPass(src, k, border), k, border);
}

Image median(const Image& src, int radius, BorderMode border) {
    requireNonEmpty(src, "median");
    if (radius < 0 || radius > kMaxMedianRadius)
        throw std::invalid_argument("imglib::median: yarıçap 0–" + std::to_string(kMaxMedianRadius) +
                                    " aralığında olmalı");
    if (radius == 0) return src;
    const int w = src.width();
    const int h = src.height();
    const int ch = src.channels();
    const int r = radius;
    const int rank = (2 * r + 1) * (2 * r + 1) / 2; // ortancanın sırası (0'dan)
    const std::vector<int> xs = borderTable(w, r, border);
    const std::vector<int> ys = borderTable(h, r, border);
    Image dst(w, h, ch);

    // Her satır kendi histogramıyla baştan kurulduğu için satırlar bağımsızdır: iş parçacıklarına bölünür.
    // Bir satırın işi pencere yüksekliğiyle (2r+1) orantılı; parça büyüklüğü buna göre seçilir.
    parallelFor(0, h, [&](int y0, int y1) {
        std::array<int, 256> hist{};
        for (int c = 0; c < ch; ++c) {
            const auto value = [&](int tx, int ty) -> int { // Zero modunda görüntü dışı 0
                const int sx = xs[tx + r];
                const int sy = ys[ty + r];
                return (sx < 0 || sy < 0) ? 0 : src.row(sy)[sx * ch + c];
            };
            for (int y = y0; y < y1; ++y) {
                // Satır başında pencerenin histogramı kurulur; sonra pencere sağa kaydıkça yalnızca
                // soldan çıkan ve sağdan giren sütun (2r+1 değer) güncellenir.
                hist.fill(0);
                int m = 0;     // medyan adayı
                int below = 0; // pencerede m'den küçük değer sayısı
                const auto add = [&](int v) {
                    ++hist[v];
                    if (v < m) ++below;
                };
                const auto remove = [&](int v) {
                    --hist[v];
                    if (v < m) --below;
                };
                for (int j = -r; j <= r; ++j)
                    for (int i = -r; i <= r; ++i) add(value(i, y + j));

                std::uint8_t* d = dst.row(y);
                for (int x = 0; x < w; ++x) {
                    // m'yi kaydır: below ≤ rank < below + hist[m] sağlanınca m ortancadır.
                    while (below > rank) {
                        --m;
                        below -= hist[m];
                    }
                    while (below + hist[m] <= rank) {
                        below += hist[m];
                        ++m;
                    }
                    d[x * ch + c] = static_cast<std::uint8_t>(m);
                    if (x + 1 < w)
                        for (int j = -r; j <= r; ++j) {
                            remove(value(x - r, y + j));
                            add(value(x + r + 1, y + j));
                        }
                }
            }
        }
    }, rowGrain(w, ch, 2 * r + 1));
    return dst;
}

Image bilateral(const Image& src, double sigmaSpace, double sigmaColor) {
    requireNonEmpty(src, "bilateral");
    if (!(sigmaSpace > 0.0) || sigmaSpace > kMaxBilateralSigma)
        throw std::invalid_argument("imglib::bilateral: σ uzay 0–" +
                                    std::to_string(static_cast<int>(kMaxBilateralSigma)) + " aralığında olmalı");
    if (!(sigmaColor > 0.0) || !std::isfinite(sigmaColor))
        throw std::invalid_argument("imglib::bilateral: σ renk pozitif olmalı");
    const int w = src.width();
    const int h = src.height();
    const int ch = src.channels();
    const int color = colorChannels(ch);
    const int r = std::max(1, static_cast<int>(std::ceil(2.0 * sigmaSpace)));
    const int side = 2 * r + 1;

    // Ağırlık tabloları: uzaklık (pencere konumu başına) ve kanal farkı (0–255). Kanalların Gauss'larının
    // çarpımı, renk farkının Öklid uzunluğunun Gauss'una eşittir: e^(−Σd²/2σ²) = Π e^(−d²/2σ²).
    std::vector<float> spatial(static_cast<std::size_t>(side * side));
    for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx)
            spatial[static_cast<std::size_t>((dy + r) * side + dx + r)] =
                static_cast<float>(std::exp(-(dx * dx + dy * dy) / (2.0 * sigmaSpace * sigmaSpace)));
    std::array<float, 256> range{};
    for (int d = 0; d < 256; ++d)
        range[static_cast<std::size_t>(d)] = static_cast<float>(std::exp(-(d * d) / (2.0 * sigmaColor * sigmaColor)));
    const std::vector<int> xs = borderTable(w, r, BorderMode::Clamp);
    const std::vector<int> ys = borderTable(h, r, BorderMode::Clamp);

    Image dst(w, h, ch);
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* srow = src.row(y);
                std::uint8_t* d = dst.row(y);
                for (int x = 0; x < w; ++x) {
                    const std::uint8_t* center = srow + static_cast<std::size_t>(x) * static_cast<std::size_t>(ch);
                    std::array<float, 3> sum{};
                    float total = 0.0f;
                    for (int dy = -r; dy <= r; ++dy) {
                        const std::uint8_t* nrow = src.row(ys[static_cast<std::size_t>(y + dy + r)]);
                        const float* sw = spatial.data() + static_cast<std::size_t>((dy + r) * side);
                        for (int dx = -r; dx <= r; ++dx) {
                            const std::uint8_t* p =
                                nrow + static_cast<std::size_t>(xs[static_cast<std::size_t>(x + dx + r)]) * static_cast<std::size_t>(ch);
                            float weight = sw[dx + r];
                            for (int c = 0; c < color; ++c) weight *= range[static_cast<std::size_t>(std::abs(p[c] - center[c]))];
                            total += weight;
                            for (int c = 0; c < color; ++c) sum[static_cast<std::size_t>(c)] += weight * p[c];
                        }
                    }
                    std::uint8_t* out = d + static_cast<std::size_t>(x) * static_cast<std::size_t>(ch);
                    for (int c = 0; c < color; ++c) // total ≥ merkez ağırlığı (1): sıfıra bölme yok
                        out[c] = saturateByte(static_cast<double>(sum[static_cast<std::size_t>(c)] / total));
                    if (color < ch) out[color] = center[color]; // alfa
                }
            }
        },
        rowGrain(w, ch, side * side));
    return dst;
}

// ---------------------------------------------------------------- keskinleştirme

Image sharpen(const Image& src, double amount) {
    requireNonEmpty(src, "sharpen");
    checkAmount(amount, "sharpen");
    if (amount == 0.0) return src;
    const auto a = static_cast<float>(amount);
    const Kernel k{{0, -a, 0}, {-a, 1 + 4 * a, -a}, {0, -a, 0}};
    return convolve(src, k, BorderMode::Clamp);
}

Image unsharpMask(const Image& src, double sigma, double amount, int threshold) {
    requireNonEmpty(src, "unsharpMask");
    checkAmount(amount, "unsharpMask");
    if (threshold < 0 || threshold > 255)
        throw std::invalid_argument("imglib::unsharpMask: eşik 0–255 aralığında olmalı");
    if (amount == 0.0) return src;
    const std::vector<float> k = gaussianKernel1D(sigma);
    const ImageF blurred = verticalPass<float>(horizontalPass(src, k, BorderMode::Clamp), k, BorderMode::Clamp);
    Image dst(src.width(), src.height(), src.channels());
    const std::size_t len = src.rowSize();
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* s = src.row(y);
                const float* b = blurred.row(y);
                std::uint8_t* d = dst.row(y);
                for (std::size_t i = 0; i < len; ++i) {
                    const double detail = s[i] - static_cast<double>(b[i]); // ayrıntı = girdi − bulanık
                    d[i] = std::abs(detail) < threshold ? s[i] : saturateByte(s[i] + amount * detail);
                }
            }
        },
        rowGrain(src.width(), src.channels(), 0.5));
    return dst;
}

// ---------------------------------------------------------------- kenar bulma

Gradient gradient(const Image& src, EdgeOperator op, BorderMode border) {
    requireNonEmpty(src, "gradient");
    const ImageF gray = grayFloat(src);
    // Sobel = [1 2 1]ᵀ · [−1 0 1]: türevle birlikte dik yönde yumuşatır. Prewitt aynı, yumuşatma [1 1 1].
    constexpr std::array<float, 3> diff{-1.0f, 0.0f, 1.0f};
    const std::array<float, 3> smooth =
        op == EdgeOperator::Sobel ? std::array<float, 3>{1.0f, 2.0f, 1.0f} : std::array<float, 3>{1.0f, 1.0f, 1.0f};
    return Gradient{convolveSeparable(gray, diff, smooth, border), convolveSeparable(gray, smooth, diff, border)};
}

ImageF magnitude(const Gradient& g) {
    requireNonEmpty(g.gx, "magnitude");
    if (!g.gx.sameShape(g.gy)) throw std::invalid_argument("imglib::magnitude: gx ve gy aynı boyutta olmalı");
    ImageF out(g.gx.width(), g.gx.height(), g.gx.channels());
    const std::size_t len = out.rowSize();
    parallelFor(
        0, out.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const float* a = g.gx.row(y);
                const float* b = g.gy.row(y);
                float* d = out.row(y);
                for (std::size_t i = 0; i < len; ++i) d[i] = std::sqrt(a[i] * a[i] + b[i] * b[i]);
            }
        },
        rowGrain(out.width(), out.channels(), 0.5));
    return out;
}

Image edges(const Image& src, EdgeOperator op, bool normalize) {
    return toByteScaled(magnitude(gradient(src, op)), normalize);
}

Image laplacian(const Image& src, bool diagonals, bool normalize) {
    requireNonEmpty(src, "laplacian");
    const Kernel k = diagonals ? Kernel{{1, 1, 1}, {1, -8, 1}, {1, 1, 1}} : Kernel{{0, 1, 0}, {1, -4, 1}, {0, 1, 0}};
    ImageF response = convolve(grayFloat(src), k, BorderMode::Reflect);
    mapRows(response, response, [](float v) { return std::abs(v); });
    return toByteScaled(response, normalize);
}

Image canny(const Image& src, double sigma, double low, double high) {
    requireNonEmpty(src, "canny");
    if (!std::isfinite(sigma) || !(low >= 0.0) || !(high >= 0.0) || !std::isfinite(low) || !std::isfinite(high))
        throw std::invalid_argument("imglib::canny: σ sonlu, eşikler 0 ya da pozitif olmalı");
    if (low > high) std::swap(low, high);
    ImageF gray = grayFloat(src);
    if (sigma > 0.0) {
        const std::vector<float> g = gaussianKernel1D(sigma);
        gray = convolveSeparable(gray, g, g, BorderMode::Reflect);
    }
    constexpr std::array<float, 3> diff{-1.0f, 0.0f, 1.0f};
    constexpr std::array<float, 3> smooth{1.0f, 2.0f, 1.0f};
    const Gradient g{convolveSeparable(gray, diff, smooth, BorderMode::Reflect),
                     convolveSeparable(gray, smooth, diff, BorderMode::Reflect)};
    const ImageF& gx = g.gx;
    const ImageF& gy = g.gy;
    const ImageF mag = magnitude(g);
    const int w = mag.width();
    const int h = mag.height();
    const auto at = [&](int x, int y) { // görüntü dışı 0: kenar pikselleri de karşılaştırılabilir
        return (x < 0 || y < 0 || x >= w || y >= h) ? 0.0f : mag.row(y)[x];
    };

    // En büyük olmayanı bastır. Yön dört sektöre yuvarlanır (0°, 45°, 90°, 135°); piksel, gradyan
    // doğrultusundaki iki komşusundan biri daha güçlüyse kenar değildir. Eşit büyüklükte iki komşudan
    // yalnızca biri kalsın diye bir yanda >, öbür yanda ≥ kullanılır. 0 = yok, 1 = zayıf, 2 = kesin.
    constexpr float kTan22 = 0.41421356f; // tan 22.5°
    constexpr float kTan67 = 2.41421356f; // tan 67.5°
    std::vector<std::uint8_t> cls(mag.pixelCount(), 0);
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y)
                for (int x = 0; x < w; ++x) {
                    const float m = mag.row(y)[x];
                    if (m < low || m == 0.0f) continue;
                    const float ax = std::abs(gx.row(y)[x]);
                    const float ay = std::abs(gy.row(y)[x]);
                    float before = 0.0f;
                    float after = 0.0f;
                    if (ay <= ax * kTan22) { // yatay gradyan → dikey kenar: sol / sağ
                        before = at(x - 1, y);
                        after = at(x + 1, y);
                    } else if (ay >= ax * kTan67) { // dikey gradyan: üst / alt
                        before = at(x, y - 1);
                        after = at(x, y + 1);
                    } else if ((gx.row(y)[x] > 0.0f) == (gy.row(y)[x] > 0.0f)) { // ↘ yönü
                        before = at(x - 1, y - 1);
                        after = at(x + 1, y + 1);
                    } else { // ↗ yönü
                        before = at(x + 1, y - 1);
                        after = at(x - 1, y + 1);
                    }
                    if (m > before && m >= after)
                        cls[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] =
                            m >= high ? 2 : 1;
                }
        },
        rowGrain(w, 1, 4.0));

    // Histerezis: kesin kenarlardan başlayıp 8 komşulukla zayıf piksellere yayıl (yığınla derinlik öncelikli).
    Image dst(w, h, 1);
    std::uint8_t* out = dst.data();
    std::vector<int> stack;
    for (int start = 0, n = w * h; start < n; ++start) {
        if (cls[static_cast<std::size_t>(start)] != 2 || out[start] != 0) continue;
        out[start] = 255;
        stack.push_back(start);
        while (!stack.empty()) {
            const int p = stack.back();
            stack.pop_back();
            const int px = p % w;
            const int py = p / w;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int qx = px + dx;
                    const int qy = py + dy;
                    if (qx < 0 || qy < 0 || qx >= w || qy >= h) continue;
                    const int q = qy * w + qx;
                    if (cls[static_cast<std::size_t>(q)] != 0 && out[q] == 0) {
                        out[q] = 255;
                        stack.push_back(q);
                    }
                }
        }
    }
    return dst;
}

Image emboss(const Image& src, double strength) {
    requireNonEmpty(src, "emboss");
    if (!(strength > 0.0) || !std::isfinite(strength))
        throw std::invalid_argument("imglib::emboss: güç pozitif olmalı");
    const auto s = static_cast<float>(strength);
    const Kernel k{{-s, -s, 0}, {-s, 0, s}, {0, s, s}}; // sol üstten sağ alta türev; düz bölge → 0
    return convolve(src.channels() == 1 ? src : grayscale(src), k, BorderMode::Clamp, 128.0);
}

Image toByteScaled(const ImageF& src, bool normalize) {
    requireNonEmpty(src, "toByteScaled");
    double scale = 1.0;
    if (normalize) {
        // Satır başına en büyük değer paralel bulunur; sonra satırların en büyüğü.
        std::vector<float> rowMax(static_cast<std::size_t>(src.height()));
        const std::size_t len = src.rowSize();
        parallelFor(
            0, src.height(),
            [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    const float* r = src.row(y);
                    rowMax[static_cast<std::size_t>(y)] = *std::max_element(r, r + len);
                }
            },
            rowGrain(src.width(), src.channels(), 0.25));
        const float top = *std::max_element(rowMax.begin(), rowMax.end());
        if (top > 0.0f) scale = 255.0 / static_cast<double>(top);
    }
    Image out(src.width(), src.height(), src.channels());
    mapRows(src, out, [scale](float v) { return saturateByte(static_cast<double>(v) * scale); });
    return out;
}

} // namespace imglib::ops
