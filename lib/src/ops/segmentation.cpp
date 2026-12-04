// Bölütleme: Otsu ve uyarlamalı eşik, morfoloji (kayan en küçük / en büyük), bağlı bileşen etiketleme.
#include <imglib/ops/segmentation.hpp>

#include <imglib/ops/neighborhood.hpp>
#include <imglib/ops/point.hpp>
#include <imglib/parallel.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace imglib::ops {
namespace {

// ---------------------------------------------------------------- morfoloji

template <bool Max>
constexpr std::uint8_t pick(std::uint8_t a, std::uint8_t b) noexcept {
    return Max ? std::max(a, b) : std::min(a, b);
}

// Satırın kenarları R piksel uzatılmış kopyası (kenar pikseli tekrarlanır). En küçük / en büyük değer
// için bu, pencerenin görüntü dışında kalan kısmını saymamakla aynıdır: kenar pikseli zaten penceredir.
void padRowReplicate(const std::uint8_t* s, int w, int ch, int R, std::uint8_t* out) {
    const auto cc = static_cast<std::size_t>(ch);
    const std::uint8_t* last = s + static_cast<std::size_t>(w - 1) * cc;
    for (int t = 0; t < R; ++t) {
        std::copy_n(s, cc, out + static_cast<std::size_t>(t) * cc);
        std::copy_n(last, cc, out + static_cast<std::size_t>(R + w + t) * cc);
    }
    std::copy_n(s, static_cast<std::size_t>(w) * cc, out + static_cast<std::size_t>(R) * cc);
}

// Yatay kayan uç değer, yarıçap wr ≤ R: d[e] = uç(p[e + t·ch]), t = R − wr … R + wr.
// Pencerenin her konumu için bütün satır tek seferde işlenir: iç döngü düz bellekte, SIMD'ye uygun.
template <bool Max>
void rowExtreme(const std::uint8_t* padded, int R, int wr, std::size_t len, int ch, std::uint8_t* d) {
    const auto cc = static_cast<std::size_t>(ch);
    const std::uint8_t* base = padded + static_cast<std::size_t>(R - wr) * cc;
    std::copy_n(base, len, d);
    for (int t = 1; t <= 2 * wr; ++t) {
        const std::uint8_t* p = base + static_cast<std::size_t>(t) * cc;
        for (std::size_t e = 0; e < len; ++e) d[e] = pick<Max>(d[e], p[e]);
    }
}

// Tek aşındırma (Max = false) ya da genişletme (Max = true).
template <bool Max>
Image extreme(const Image& src, int r, MorphShape shape) {
    const int w = src.width();
    const int h = src.height();
    const int ch = src.channels();
    const std::size_t len = src.rowSize();
    const std::size_t paddedLen = static_cast<std::size_t>(w + 2 * r) * static_cast<std::size_t>(ch);

    std::vector<std::uint8_t> padded(paddedLen * static_cast<std::size_t>(h));
    const auto paddedRow = [&](int y) { return padded.data() + static_cast<std::size_t>(y) * paddedLen; };
    parallelFor(
        0, h,
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) padRowReplicate(src.row(y), w, ch, r, paddedRow(y));
        },
        rowGrain(w, ch, 0.25));

    Image dst(w, h, ch);
    if (shape == MorphShape::Square) {
        // Kare pencere ayrılabilir: önce satırlarda yarıçap r, sonra sütunlarda r.
        Image horizontal(w, h, ch);
        const int grain = rowGrain(w, ch, (2 * r + 1) / 8.0);
        parallelFor(
            0, h,
            [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) rowExtreme<Max>(paddedRow(y), r, r, len, ch, horizontal.row(y));
            },
            grain);
        parallelFor(
            0, h,
            [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) {
                    const int top = std::max(0, y - r);
                    const int bottom = std::min(h - 1, y + r);
                    std::uint8_t* d = dst.row(y);
                    std::copy_n(horizontal.row(top), len, d);
                    for (int t = top + 1; t <= bottom; ++t) {
                        const std::uint8_t* p = horizontal.row(t);
                        for (std::size_t e = 0; e < len; ++e) d[e] = pick<Max>(d[e], p[e]);
                    }
                }
            },
            grain);
    } else {
        // Disk: pencerenin dy satırı kendi yarı genişliğiyle süzülür, sonuçların uç değeri alınır.
        // Görüntü dışındaki satırlar atlanır: onların katkısı kenar satırının katkısının alt kümesidir.
        std::vector<int> half(static_cast<std::size_t>(2 * r + 1));
        for (int dy = -r; dy <= r; ++dy)
            half[static_cast<std::size_t>(dy + r)] = static_cast<int>(std::sqrt(static_cast<double>(r * r + r - dy * dy)));
        parallelFor(
            0, h,
            [&](int y0, int y1) {
                std::vector<std::uint8_t> line(len);
                for (int y = y0; y < y1; ++y) {
                    std::uint8_t* d = dst.row(y);
                    bool first = true;
                    for (int dy = -r; dy <= r; ++dy) {
                        const int sy = y + dy;
                        if (sy < 0 || sy >= h) continue;
                        const int wr = half[static_cast<std::size_t>(dy + r)];
                        if (first) {
                            rowExtreme<Max>(paddedRow(sy), r, wr, len, ch, d);
                            first = false;
                        } else {
                            rowExtreme<Max>(paddedRow(sy), r, wr, len, ch, line.data());
                            for (std::size_t e = 0; e < len; ++e) d[e] = pick<Max>(d[e], line[e]);
                        }
                    }
                }
            },
            rowGrain(w, ch, (2 * r + 1) * (r + 1) / 8.0));
    }

    if (colorChannels(ch) != ch) { // alfa kanalı olduğu gibi kalır
        const std::size_t n = src.pixelCount();
        const auto a = static_cast<std::size_t>(ch - 1);
        for (std::size_t i = 0; i < n; ++i) dst.data()[i * static_cast<std::size_t>(ch) + a] = src.data()[i * static_cast<std::size_t>(ch) + a];
    }
    return dst;
}

// ---------------------------------------------------------------- etiket çizimi

// 5 × 7 rakam yazı tipi: her satır 5 bit, en soldaki piksel en yüksek bit.
constexpr std::uint8_t kDigits[10][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, // 0
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 1
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, // 2
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, // 3
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, // 4
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, // 5
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, // 6
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // 7
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, // 8
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, // 9
};

// RGB görüntüde dikdörtgeni (sınırlar dahil, görüntüye kırpılmış) renkle karıştırır: alpha = 1 → tam renk.
void blendRect(Image& img, int x0, int y0, int x1, int y1, const std::array<std::uint8_t, 3>& color, double alpha) {
    x0 = std::max(x0, 0);
    y0 = std::max(y0, 0);
    x1 = std::min(x1, img.width() - 1);
    y1 = std::min(y1, img.height() - 1);
    for (int y = y0; y <= y1; ++y) {
        std::uint8_t* d = img.row(y);
        for (int x = x0; x <= x1; ++x)
            for (int c = 0; c < 3; ++c) {
                std::uint8_t& v = d[x * 3 + c];
                v = saturateByte(v + alpha * (color[static_cast<std::size_t>(c)] - v));
            }
    }
}

// Numarayı (cx, cy) merkezli, koyu yarı saydam bir kutu içinde beyaz rakamlarla yazar.
void drawNumber(Image& img, int number, double cx, double cy, int scale) {
    const std::string text = std::to_string(number);
    const int n = static_cast<int>(text.size());
    const int textW = (6 * n - 1) * scale;
    const int textH = 7 * scale;
    const int pad = std::max(1, scale);
    const int x0 = static_cast<int>(std::lround(cx)) - textW / 2;
    const int y0 = static_cast<int>(std::lround(cy)) - textH / 2;
    blendRect(img, x0 - pad, y0 - pad, x0 + textW - 1 + pad, y0 + textH - 1 + pad, {0, 0, 0}, 0.6);
    for (int i = 0; i < n; ++i) {
        const auto& glyph = kDigits[text[static_cast<std::size_t>(i)] - '0'];
        for (int gy = 0; gy < 7; ++gy)
            for (int gx = 0; gx < 5; ++gx)
                if (glyph[gy] & (0x10 >> gx)) {
                    const int px = x0 + (i * 6 + gx) * scale;
                    const int py = y0 + gy * scale;
                    blendRect(img, px, py, px + scale - 1, py + scale - 1, {255, 255, 255}, 1.0);
                }
    }
}

} // namespace

// ---------------------------------------------------------------- eşikleme

int otsuLevel(const Histogram& h) {
    double total = 0.0;
    double sumAll = 0.0;
    for (int v = 0; v < 256; ++v) {
        total += h[static_cast<std::size_t>(v)];
        sumAll += static_cast<double>(v) * h[static_cast<std::size_t>(v)];
    }
    // t ve altı koyu sınıf (B), üstü açık sınıf (F). Sınıflar arası varyans: wB · wF · (μB − μF)².
    double wB = 0.0;
    double sumB = 0.0;
    double best = 0.0;
    int first = -1;
    int last = -1;
    for (int t = 0; t < 255; ++t) {
        wB += h[static_cast<std::size_t>(t)];
        sumB += static_cast<double>(t) * h[static_cast<std::size_t>(t)];
        if (wB == 0.0) continue;
        const double wF = total - wB;
        if (wF == 0.0) break;
        const double diff = sumB / wB - (sumAll - sumB) / wF;
        const double between = wB * wF * diff * diff;
        if (between > best) {
            best = between;
            first = last = t;
        } else if (between == best && first >= 0) {
            last = t; // eşit varyans (boş ton aralığı): aralığın sonunu izle
        }
    }
    if (first < 0) return 128; // tek ton (ya da boş histogram): ayrılacak iki sınıf yok
    return (first + last) / 2 + 1;
}

Image adaptiveThreshold(const Image& src, int radius, double offset) {
    requireNonEmpty(src, "adaptiveThreshold");
    if (radius < 1 || radius > kMaxBlurRadius)
        throw std::invalid_argument("imglib::adaptiveThreshold: yarıçap 1–" + std::to_string(kMaxBlurRadius) +
                                    " aralığında olmalı");
    if (!std::isfinite(offset)) throw std::invalid_argument("imglib::adaptiveThreshold: ofset sonlu olmalı");
    const Image gray = grayscale(src);
    const Image mean = boxBlur(gray, radius, BorderMode::Reflect); // yerel ortalama: kayan toplamla, O(1)/piksel
    Image dst(gray.width(), gray.height(), 1);
    const std::uint8_t* g = gray.data();
    const std::uint8_t* m = mean.data();
    std::uint8_t* d = dst.data();
    for (std::size_t i = 0, n = gray.size(); i < n; ++i) d[i] = g[i] + offset < m[i] ? 0 : 255;
    return dst;
}

// ---------------------------------------------------------------- morfoloji

Image morphology(const Image& src, MorphOp op, int radius, MorphShape shape) {
    requireNonEmpty(src, "morphology");
    if (radius < 0 || radius > kMaxMorphRadius)
        throw std::invalid_argument("imglib::morphology: yarıçap 0–" + std::to_string(kMaxMorphRadius) +
                                    " aralığında olmalı");
    if (radius == 0) return src;
    switch (op) {
    case MorphOp::Erode: return extreme<false>(src, radius, shape);
    case MorphOp::Dilate: return extreme<true>(src, radius, shape);
    case MorphOp::Open: return extreme<true>(extreme<false>(src, radius, shape), radius, shape);
    case MorphOp::Close: return extreme<false>(extreme<true>(src, radius, shape), radius, shape);
    }
    return src;
}

// ---------------------------------------------------------------- bağlı bileşenler

Labeling labelComponents(const Image& binary, Connectivity connectivity, int minArea) {
    requireNonEmpty(binary, "labelComponents");
    if (minArea < 0) throw std::invalid_argument("imglib::labelComponents: en küçük alan 0 ya da pozitif olmalı");
    const int w = binary.width();
    const int h = binary.height();
    const int ch = binary.channels();
    const bool eight = connectivity == Connectivity::Eight;

    Labeling out;
    out.width = w;
    out.height = h;
    out.labels.assign(binary.pixelCount(), 0);

    // Birleşim-bul: parent[a] == a ise a köktür. Birleşince küçük numara kök olur; böylece bir bileşenin
    // kökü, onun satır taramasındaki ilk pikseline verilen etikettir.
    std::vector<int> parent{0};
    const auto find = [&parent](int a) {
        while (parent[static_cast<std::size_t>(a)] != a) {
            parent[static_cast<std::size_t>(a)] = parent[static_cast<std::size_t>(parent[static_cast<std::size_t>(a)])];
            a = parent[static_cast<std::size_t>(a)]; // yol yarılama: ağaç her aramada kısalır
        }
        return a;
    };

    // 1) Geçici etiketler: her ön plan pikseli önceden taranmış komşularından (sol, üst; sekizlide üst
    //    köşegenler) etiket alır; farklı etiketli komşular aynı bileşendir → birleştirilir.
    for (int y = 0; y < h; ++y) {
        const std::uint8_t* s = binary.row(y);
        int* row = out.labels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        const int* up = y > 0 ? row - w : nullptr;
        for (int x = 0; x < w; ++x) {
            if (s[static_cast<std::size_t>(x) * static_cast<std::size_t>(ch)] == 0) continue;
            int label = 0;
            const auto join = [&](int other) {
                if (other == 0) return;
                const int b = find(other);
                if (label == 0) {
                    label = b;
                } else if (b != label) {
                    const int keep = std::min(label, b);
                    parent[static_cast<std::size_t>(std::max(label, b))] = keep;
                    label = keep;
                }
            };
            if (x > 0) join(row[x - 1]);
            if (up != nullptr) {
                join(up[x]);
                if (eight) {
                    if (x > 0) join(up[x - 1]);
                    if (x + 1 < w) join(up[x + 1]);
                }
            }
            if (label == 0) { // yeni bileşen başlıyor
                label = static_cast<int>(parent.size());
                parent.push_back(label);
            }
            row[x] = label;
        }
    }

    // 2) Her piksel kök etiketine çevrilir; köklerin alanı sayılır.
    std::vector<int> area(parent.size(), 0);
    for (int& label : out.labels)
        if (label != 0) {
            label = find(label);
            ++area[static_cast<std::size_t>(label)];
        }

    // 3) Kalıcı numaralar: kökler artan sırada (= ilk piksel sırası); küçük bileşenler zemine.
    std::vector<int> number(parent.size(), 0);
    int count = 0;
    for (std::size_t root = 1; root < parent.size(); ++root)
        if (parent[root] == static_cast<int>(root) && area[root] >= std::max(minArea, 1)) number[root] = ++count;

    out.components.assign(static_cast<std::size_t>(count), ComponentStats{});
    for (ComponentStats& c : out.components) {
        c.left = w;
        c.top = h;
        c.right = -1;
        c.bottom = -1;
    }
    for (int y = 0; y < h; ++y) {
        int* row = out.labels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        for (int x = 0; x < w; ++x) {
            const int label = number[static_cast<std::size_t>(row[x])];
            row[x] = label;
            if (label == 0) continue;
            ComponentStats& c = out.components[static_cast<std::size_t>(label - 1)];
            ++c.area;
            c.left = std::min(c.left, x);
            c.right = std::max(c.right, x);
            c.top = std::min(c.top, y);
            c.bottom = std::max(c.bottom, y);
            c.cx += x;
            c.cy += y;
        }
    }
    for (ComponentStats& c : out.components) {
        c.cx /= c.area;
        c.cy /= c.area;
    }
    return out;
}

std::array<std::uint8_t, 3> labelColor(int label) noexcept {
    if (label <= 0) return {0, 0, 0};
    constexpr double kGolden = 0.6180339887498949; // ardışık tonlar çemberde en uzak kalacak şekilde dağılır
    const double hue = std::fmod(0.1 + label * kGolden, 1.0) * 360.0;
    return hsvToRgb(Hsv{hue, 0.75, 1.0});
}

Image colorizeLabels(const Labeling& labeling) {
    if (labeling.width <= 0 || labeling.height <= 0)
        throw std::invalid_argument("imglib::colorizeLabels: boş etiketleme");
    std::vector<std::array<std::uint8_t, 3>> colors(static_cast<std::size_t>(labeling.count()) + 1);
    for (std::size_t i = 0; i < colors.size(); ++i) colors[i] = labelColor(static_cast<int>(i));
    Image dst(labeling.width, labeling.height, 3);
    std::uint8_t* d = dst.data();
    for (const int label : labeling.labels) {
        const auto& c = colors[static_cast<std::size_t>(label)];
        d = std::copy(c.begin(), c.end(), d);
    }
    return dst;
}

Image overlayLabels(const Image& src, const Labeling& labeling) {
    requireNonEmpty(src, "overlayLabels");
    if (src.width() != labeling.width || src.height() != labeling.height)
        throw std::invalid_argument("imglib::overlayLabels: görüntü ve etiketleme aynı boyutta olmalı");
    Image dst = toRgb(src);
    std::vector<std::array<std::uint8_t, 3>> colors(static_cast<std::size_t>(labeling.count()) + 1);
    for (std::size_t i = 0; i < colors.size(); ++i) colors[i] = labelColor(static_cast<int>(i));

    // Bileşen pikselleri renge doğru karıştırılır: nesnenin dokusu görünür kalır.
    std::uint8_t* d = dst.data();
    for (const int label : labeling.labels) {
        if (label != 0) {
            const auto& c = colors[static_cast<std::size_t>(label)];
            for (int k = 0; k < 3; ++k) d[k] = saturateByte(d[k] + 0.55 * (c[static_cast<std::size_t>(k)] - d[k]));
        }
        d += 3;
    }
    // Kapsayan dikdörtgen (nesnenin hemen dışında) ve merkezde numara. Kalınlık görüntü boyuyla büyür.
    const int thick = std::max(1, std::min(src.width(), src.height()) / 300);
    for (int i = 0; i < labeling.count(); ++i) {
        const ComponentStats& c = labeling.components[static_cast<std::size_t>(i)];
        const auto& color = colors[static_cast<std::size_t>(i) + 1];
        const int l = c.left - thick;
        const int t = c.top - thick;
        const int r = c.right + thick;
        const int b = c.bottom + thick;
        blendRect(dst, l, t, r, t + thick - 1, color, 1.0);
        blendRect(dst, l, b - thick + 1, r, b, color, 1.0);
        blendRect(dst, l, t, l + thick - 1, b, color, 1.0);
        blendRect(dst, r - thick + 1, t, r, b, color, 1.0);
    }
    for (int i = 0; i < labeling.count(); ++i) {
        const ComponentStats& c = labeling.components[static_cast<std::size_t>(i)];
        const int side = std::min(c.right - c.left, c.bottom - c.top) + 1;
        if (side < 9) continue; // çok küçük nesnede numara nesneyi örter
        drawNumber(dst, i + 1, c.cx, c.cy, std::clamp(side / 24, 1, 6));
    }
    return dst;
}

} // namespace imglib::ops
