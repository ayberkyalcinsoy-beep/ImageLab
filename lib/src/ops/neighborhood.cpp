#include <imglib/ops/neighborhood.hpp>

#include <imglib/ops/point.hpp>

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
template <PixelType In>
ImageF horizontalPass(const BasicImage<In>& src, std::span<const float> k, BorderMode border) {
    const int ch = src.channels();
    const int taps = static_cast<int>(k.size());
    const std::vector<int> xs = borderTable(src.width(), taps / 2, border);
    const std::size_t len = src.rowSize();
    std::vector<float> padded(xs.size() * static_cast<std::size_t>(ch));
    ImageF dst(src.width(), src.height(), ch); // sıfırla başlar
    for (int y = 0; y < src.height(); ++y) {
        padRow(src.row(y), xs, ch, padded.data());
        float* d = dst.row(y);
        for (int i = 0; i < taps; ++i) {
            const float weight = k[i];
            const float* p = padded.data() + static_cast<std::size_t>(i * ch);
            for (std::size_t e = 0; e < len; ++e) d[e] += weight * p[e];
        }
    }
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
    std::vector<float> acc(len);
    for (int y = 0; y < h; ++y) {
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
    return dst;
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
    // (iç döngüde kenar kontrolü yok, ek bellek görüntü boyutundan bağımsız).
    std::vector<float> ring(paddedLen * static_cast<std::size_t>(kh));
    const auto slot = [&](int v) { return ring.data() + static_cast<std::size_t>(v % kh) * paddedLen; };
    const auto load = [&](int v) {
        if (ys[v] >= 0) padRow(src.row(ys[v]), xs, ch, slot(v));
    };
    for (int v = 0; v < kh - 1; ++v) load(v);

    ImageF dst(src.width(), h, ch); // sıfırla başlar
    for (int y = 0; y < h; ++y) {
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
    return dst;
}

Image convolve(const Image& src, const Kernel& k, BorderMode border, double offset, bool absolute) {
    requireNonEmpty(src, "convolve");
    const ImageF response = convolve(toFloat(src), k, border);
    Image dst(src.width(), src.height(), src.channels());
    std::transform(response.begin(), response.end(), dst.begin(), [offset, absolute](float v) {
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

    // 1) Yatay kayan toplam: pencere bir adım kayınca sağdan giren değer eklenir, soldan çıkan çıkarılır.
    const std::vector<int> xs = borderTable(w, r, border);
    std::vector<std::uint32_t> sums(len * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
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

    // 2) Dikey kayan toplam: aynı fikir, bütün satırlar üzerinde.
    const std::vector<int> ys = borderTable(h, r, border);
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
    for (int t = -r; t <= r; ++t) addRow(t, false);
    const auto area = static_cast<std::uint32_t>((2 * r + 1) * (2 * r + 1));
    Image dst(w, h, ch);
    for (int y = 0; y < h; ++y) {
        std::uint8_t* d = dst.row(y);
        for (std::size_t i = 0; i < len; ++i) d[i] = static_cast<std::uint8_t>((acc[i] + area / 2) / area);
        if (y + 1 < h) {
            addRow(y + r + 1, false); // önce ekle, sonra çıkar: işaretsiz toplam hiç eksiye düşmez
            addRow(y - r, true);
        }
    }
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
    std::array<int, 256> hist{};

    for (int c = 0; c < ch; ++c) {
        const auto value = [&](int tx, int ty) -> int { // Zero modunda görüntü dışı 0
            const int sx = xs[tx + r];
            const int sy = ys[ty + r];
            return (sx < 0 || sy < 0) ? 0 : src.row(sy)[sx * ch + c];
        };
        for (int y = 0; y < h; ++y) {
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
    const std::uint8_t* s = src.data();
    const float* b = blurred.data();
    std::uint8_t* d = dst.data();
    for (std::size_t i = 0, n = src.size(); i < n; ++i) {
        const double detail = s[i] - static_cast<double>(b[i]); // ayrıntı = girdi − bulanık
        d[i] = std::abs(detail) < threshold ? s[i] : saturateByte(s[i] + amount * detail);
    }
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
    std::transform(g.gx.begin(), g.gx.end(), g.gy.begin(), out.begin(),
                   [](float a, float b) { return std::sqrt(a * a + b * b); });
    return out;
}

Image edges(const Image& src, EdgeOperator op, bool normalize) {
    return toByteScaled(magnitude(gradient(src, op)), normalize);
}

Image laplacian(const Image& src, bool diagonals, bool normalize) {
    requireNonEmpty(src, "laplacian");
    const Kernel k = diagonals ? Kernel{{1, 1, 1}, {1, -8, 1}, {1, 1, 1}} : Kernel{{0, 1, 0}, {1, -4, 1}, {0, 1, 0}};
    ImageF response = convolve(grayFloat(src), k, BorderMode::Reflect);
    for (float& v : response) v = std::abs(v);
    return toByteScaled(response, normalize);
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
        const float top = *std::max_element(src.begin(), src.end());
        if (top > 0.0f) scale = 255.0 / static_cast<double>(top);
    }
    Image out(src.width(), src.height(), src.channels());
    std::transform(src.begin(), src.end(), out.begin(),
                   [scale](float v) { return saturateByte(static_cast<double>(v) * scale); });
    return out;
}

} // namespace imglib::ops
