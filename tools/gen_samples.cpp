// ImageLab örnek görüntü üreticisi: demo, rapor ve elle deneme için yapay ama gerçekçi görüntüler.
//
//   imagelab_samples <klasör>
//
// Hepsi koddan çizilir: telif sorunu yok, her makinede bit bit aynı sonuç. Sahneler, biçimler (PNG, JPEG,
// BMP, PGM, PPM), kanal sayıları (gri, RGB, saydam RGBA) ve boyutlar (32 × 32'den 4K'ya) bilerek farklı;
// hangi görüntüde hangi filtrenin denenebileceği samples/README.md'de yazılı.
#include <imglib/imglib.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

using imglib::Image;
namespace ops = imglib::ops;
namespace fs = std::filesystem;

namespace {

using Color = std::array<double, 3>;

double clamp01(double v) {
    return std::clamp(v, 0.0, 1.0);
}

double smoothstep(double e0, double e1, double x) {
    const double t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0 - 2.0 * t);
}

Color mix(const Color& a, const Color& b, double t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

Color scale(const Color& c, double f) {
    return {c[0] * f, c[1] * f, c[2] * f};
}

Color get(const Image& img, int x, int y) {
    return {static_cast<double>(img.at(x, y, 0)), static_cast<double>(img.at(x, y, 1)),
            static_cast<double>(img.at(x, y, 2))};
}

void put(Image& img, int x, int y, const Color& c) {
    for (int k = 0; k < 3; ++k) img.at(x, y, k) = imglib::saturateByte(c[static_cast<std::size_t>(k)]);
}

// Kaplamalı boyama: alpha ∈ [0, 1] (kenar yumuşatma için kısmi örtme).
void blend(Image& img, int x, int y, const Color& c, double alpha) {
    if (x < 0 || y < 0 || x >= img.width() || y >= img.height() || alpha <= 0.0) return;
    put(img, x, y, mix(get(img, x, y), c, std::min(alpha, 1.0)));
}

// Konuma bağlı sabit rastgele sayı [0, 1) — tohumlu, her çalıştırmada aynı.
double hash2(int x, int y, unsigned seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393U + static_cast<std::uint32_t>(y) * 668265263U +
                      seed * 2246822519U;
    h = (h ^ (h >> 13)) * 1274126177U;
    h ^= h >> 16;
    return (h & 0xFFFFFFU) / static_cast<double>(0x1000000);
}

// Değer gürültüsü: ızgara köşelerindeki rastgele değerler arasında yumuşak ara değer.
double valueNoise(double x, double y, unsigned seed) {
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const double fx = smoothstep(0.0, 1.0, x - x0);
    const double fy = smoothstep(0.0, 1.0, y - y0);
    const double a = hash2(x0, y0, seed);
    const double b = hash2(x0 + 1, y0, seed);
    const double c = hash2(x0, y0 + 1, seed);
    const double d = hash2(x0 + 1, y0 + 1, seed);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

// Fraktal gürültü: frekans ikiye katlanır, genlik yarıya iner. Sonuç yaklaşık [0, 1].
double fbm(double x, double y, unsigned seed, int octaves = 4) {
    double sum = 0.0;
    double amp = 0.5;
    double norm = 0.0;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * valueNoise(x, y, seed + static_cast<unsigned>(i) * 101U);
        norm += amp;
        x *= 2.0;
        y *= 2.0;
        amp *= 0.5;
    }
    return sum / norm;
}

// ---------------------------------------------------------------- 5 × 7 yazı tipi (Türkçe büyük harfler)

std::array<std::uint8_t, 7> baseGlyph(char c) {
    switch (c) {
    case 'A': return {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    case 'B': return {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
    case 'C': return {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
    case 'D': return {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C};
    case 'E': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
    case 'F': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
    case 'G': return {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F};
    case 'H': return {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    case 'I': return {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E};
    case 'J': return {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C};
    case 'K': return {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
    case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
    case 'M': return {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
    case 'N': return {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11};
    case 'O': return {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
    case 'P': return {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
    case 'Q': return {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D};
    case 'R': return {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
    case 'S': return {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
    case 'T': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
    case 'U': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
    case 'V': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04};
    case 'W': return {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A};
    case 'X': return {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
    case 'Y': return {0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04};
    case 'Z': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F};
    case '0': return {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E};
    case '1': return {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E};
    case '2': return {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F};
    case '3': return {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E};
    case '4': return {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02};
    case '5': return {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E};
    case '6': return {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E};
    case '7': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
    case '8': return {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E};
    case '9': return {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C};
    case '.': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C};
    case ',': return {0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08};
    case ':': return {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00};
    case ';': return {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08};
    case '-': return {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
    case '/': return {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10};
    case '(': return {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02};
    case ')': return {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08};
    case '=': return {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00};
    case '+': return {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00};
    default: return {};
    }
}

enum class Mark { None, Dots, Dot, Breve, Cedilla };

struct Glyph {
    std::array<std::uint8_t, 7> rows{};
    Mark mark = Mark::None;
};

Glyph glyphFor(char32_t c) {
    switch (c) {
    case U'Ç': return {baseGlyph('C'), Mark::Cedilla};
    case U'Ş': return {baseGlyph('S'), Mark::Cedilla};
    case U'Ğ': return {baseGlyph('G'), Mark::Breve};
    case U'İ': return {baseGlyph('I'), Mark::Dot};
    case U'Ö': return {baseGlyph('O'), Mark::Dots};
    case U'Ü': return {baseGlyph('U'), Mark::Dots};
    default: return {c < 128 ? baseGlyph(static_cast<char>(c)) : baseGlyph('?'), Mark::None};
    }
}

std::u32string decodeUtf8(std::string_view s) {
    std::u32string out;
    for (std::size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i]);
        if (b < 0x80) {
            out += static_cast<char32_t>(b);
            ++i;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < s.size()) {
            out += static_cast<char32_t>(((b & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F));
            i += 2;
        } else {
            out += U'?';
            ++i;
        }
    }
    return out;
}

// Hücre: 6 × 10 birim (üstte 2 satır şapka/nokta, 7 satır harf, altta 1 satır çengel), birim = scale piksel.
void drawText(Image& img, int x, int y, std::string_view utf8, int scale, const Color& ink, double opacity) {
    const auto cell = [&](int cx, int cy) {
        for (int py = 0; py < scale; ++py)
            for (int px = 0; px < scale; ++px) blend(img, cx + px, cy + py, ink, opacity);
    };
    int pen = x;
    for (const char32_t c : decodeUtf8(utf8)) {
        const Glyph g = glyphFor(c);
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col)
                if (g.rows[static_cast<std::size_t>(row)] & (0x10 >> col)) cell(pen + col * scale, y + (row + 2) * scale);
        switch (g.mark) {
        case Mark::Dots:
            cell(pen + 1 * scale, y);
            cell(pen + 3 * scale, y);
            break;
        case Mark::Dot: cell(pen + 2 * scale, y); break;
        case Mark::Breve:
            cell(pen + 1 * scale, y);
            cell(pen + 3 * scale, y);
            for (int col = 1; col <= 3; ++col) cell(pen + col * scale, y + scale);
            break;
        case Mark::Cedilla:
            cell(pen + 2 * scale, y + 9 * scale);
            cell(pen + 1 * scale, y + 9 * scale);
            break;
        case Mark::None: break;
        }
        pen += 6 * scale;
    }
}

// ---------------------------------------------------------------- çizim yardımcıları

constexpr double kPi = std::numbers::pi;

Color gray(double v) {
    return {v, v, v};
}

Color hsv(double h, double s, double v) {
    const auto c = ops::hsvToRgb({h, s, v});
    return {static_cast<double>(c[0]), static_cast<double>(c[1]), static_cast<double>(c[2])};
}

// [begin, end) satırlarını iş parçacıklarına bölerek boyar; shade(x, y) her piksel için bağımsız çağrılır.
template <class Shader>
void paintRows(Image& img, int begin, int end, const Shader& shade) {
    const int w = img.width();
    imglib::parallelFor(begin, end, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y)
            for (int x = 0; x < w; ++x) put(img, x, y, shade(x, y));
    });
}

template <class Shader>
void paint(Image& img, const Shader& shade) {
    paintRows(img, 0, img.height(), shade);
}

void fillRect(Image& img, int x0, int y0, int x1, int y1, const Color& c) { // [x0, x1) × [y0, y1)
    for (int y = std::max(y0, 0); y < std::min(y1, img.height()); ++y)
        for (int x = std::max(x0, 0); x < std::min(x1, img.width()); ++x) put(img, x, y, c);
}

void disk(Image& img, double cx, double cy, double r, const Color& c, double opacity = 1.0) {
    for (int y = static_cast<int>(std::floor(cy - r - 1)); y <= static_cast<int>(std::ceil(cy + r + 1)); ++y)
        for (int x = static_cast<int>(std::floor(cx - r - 1)); x <= static_cast<int>(std::ceil(cx + r + 1)); ++x)
            blend(img, x, y, c, opacity * clamp01(r + 0.5 - std::hypot(x - cx, y - cy)));
}

// Düz renk elips; angle radyan.
void ellipse(Image& img, double cx, double cy, double rx, double ry, double angle, const Color& c,
             double opacity = 1.0) {
    const double ca = std::cos(angle);
    const double sa = std::sin(angle);
    const double reach = std::max(rx, ry) + 2.0;
    for (int y = static_cast<int>(std::floor(cy - reach)); y <= static_cast<int>(std::ceil(cy + reach)); ++y)
        for (int x = static_cast<int>(std::floor(cx - reach)); x <= static_cast<int>(std::ceil(cx + reach)); ++x) {
            const double u = ((x - cx) * ca + (y - cy) * sa) / rx;
            const double v = (-(x - cx) * sa + (y - cy) * ca) / ry;
            blend(img, x, y, c, opacity * clamp01((1.0 - std::hypot(u, v)) * std::min(rx, ry) + 0.5));
        }
}

// Kalın doğru parçası, uçları yuvarlak.
void segment(Image& img, double x0, double y0, double x1, double y1, double width, const Color& c,
             double opacity = 1.0) {
    const double dx = x1 - x0;
    const double dy = y1 - y0;
    const double len2 = std::max(dx * dx + dy * dy, 1e-12);
    const double pad = width / 2.0 + 1.0;
    for (int y = static_cast<int>(std::floor(std::min(y0, y1) - pad)); y <= static_cast<int>(std::ceil(std::max(y0, y1) + pad)); ++y)
        for (int x = static_cast<int>(std::floor(std::min(x0, x1) - pad)); x <= static_cast<int>(std::ceil(std::max(x0, x1) + pad)); ++x) {
            const double t = std::clamp(((x - x0) * dx + (y - y0) * dy) / len2, 0.0, 1.0);
            const double d = std::hypot(x - (x0 + t * dx), y - (y0 + t * dy));
            blend(img, x, y, c, opacity * clamp01(width / 2.0 + 0.5 - d));
        }
}

// Köşeleri yuvarlatılmış dikdörtgen (işaretli uzaklık alanıyla kenar yumuşatma).
void roundedRect(Image& img, double x0, double y0, double x1, double y1, double radius, const Color& c) {
    const double cx = (x0 + x1) / 2.0;
    const double cy = (y0 + y1) / 2.0;
    for (int y = static_cast<int>(y0) - 1; y <= static_cast<int>(y1) + 1; ++y)
        for (int x = static_cast<int>(x0) - 1; x <= static_cast<int>(x1) + 1; ++x) {
            const double qx = std::abs(x - cx) - ((x1 - x0) / 2.0 - radius);
            const double qy = std::abs(y - cy) - ((y1 - y0) / 2.0 - radius);
            const double d = std::hypot(std::max(qx, 0.0), std::max(qy, 0.0)) + std::min(std::max(qx, qy), 0.0) - radius;
            blend(img, x, y, c, clamp01(0.5 - d));
        }
}

struct Point {
    double x = 0.0;
    double y = 0.0;
};

bool insidePolygon(const std::vector<Point>& poly, double x, double y) { // çift-tek kuralı
    bool in = false;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const Point& a = poly[i];
        const Point& b = poly[j];
        if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) in = !in;
    }
    return in;
}

// Çokgen boyama; her piksel 4 × 4 alt örnekle (kenar yumuşatma). Piksel merkezleri tam sayı koordinatta.
void fillPolygon(Image& img, const std::vector<Point>& poly, const Color& c, double opacity = 1.0) {
    double x0 = poly.front().x;
    double x1 = x0;
    double y0 = poly.front().y;
    double y1 = y0;
    for (const Point& p : poly) {
        x0 = std::min(x0, p.x);
        x1 = std::max(x1, p.x);
        y0 = std::min(y0, p.y);
        y1 = std::max(y1, p.y);
    }
    for (int y = static_cast<int>(std::floor(y0)) - 1; y <= static_cast<int>(std::ceil(y1)) + 1; ++y)
        for (int x = static_cast<int>(std::floor(x0)) - 1; x <= static_cast<int>(std::ceil(x1)) + 1; ++x) {
            int hits = 0;
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx)
                    hits += insidePolygon(poly, x - 0.375 + 0.25 * sx, y - 0.375 + 0.25 * sy) ? 1 : 0;
            blend(img, x, y, c, opacity * hits / 16.0);
        }
}

std::vector<Point> regularPolygon(double cx, double cy, double r, int sides, double rotation) {
    std::vector<Point> pts;
    for (int i = 0; i < sides; ++i) {
        const double a = rotation + 2.0 * kPi * i / sides;
        pts.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
    }
    return pts;
}

std::vector<Point> starPolygon(double cx, double cy, double outer, double inner, int points, double rotation) {
    std::vector<Point> pts;
    for (int i = 0; i < 2 * points; ++i) {
        const double r = i % 2 == 0 ? outer : inner;
        const double a = rotation + kPi * i / points;
        pts.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
    }
    return pts;
}

// Işığı sol üstten alan küre / elipsoit (yarı Lambert + parlama); colorAt(x, y) yüzey rengi.
template <class Surface>
void shadedBlob(Image& img, double cx, double cy, double rx, double ry, double angle, double shine,
                const Surface& colorAt) {
    const double ll = std::sqrt(0.45 * 0.45 + 0.62 * 0.62 + 0.64 * 0.64);
    const double lx = -0.45 / ll;
    const double ly = -0.62 / ll;
    const double lz = 0.64 / ll;
    const double ca = std::cos(angle);
    const double sa = std::sin(angle);
    const double reach = std::max(rx, ry) + 2.0;
    for (int y = static_cast<int>(std::floor(cy - reach)); y <= static_cast<int>(std::ceil(cy + reach)); ++y)
        for (int x = static_cast<int>(std::floor(cx - reach)); x <= static_cast<int>(std::ceil(cx + reach)); ++x) {
            const double dx = x - cx;
            const double dy = y - cy;
            const double u = (dx * ca + dy * sa) / rx;
            const double v = (-dx * sa + dy * ca) / ry;
            const double d = std::hypot(u, v);
            const double cover = clamp01((1.0 - d) * std::min(rx, ry) + 0.5);
            if (cover <= 0.0) continue;
            const double nz = std::sqrt(std::max(0.0, 1.0 - std::min(d * d, 1.0)));
            const double nx = u * ca - v * sa; // yerel normal → görüntü eksenleri
            const double ny = u * sa + v * ca;
            const double nl = nx * lx + ny * ly + nz * lz;
            const double spec = std::pow(std::max(0.0, 2.0 * nl * nz - lz), 40.0); // yansıyan ışık · bakış (0, 0, 1)
            Color c = scale(colorAt(x, y), 0.18 + 0.88 * std::max(nl, 0.0));
            c = mix(c, Color{255, 255, 255}, std::min(1.0, shine * spec));
            blend(img, x, y, c, cover);
        }
}

// Masaya düşen yumuşak gölge (elips, kenara doğru açılır).
void softShadow(Image& img, double cx, double cy, double rx, double ry, double strength) {
    for (int y = static_cast<int>(cy - 1.5 * ry) - 1; y <= static_cast<int>(cy + 1.5 * ry) + 1; ++y)
        for (int x = static_cast<int>(cx - 1.5 * rx) - 1; x <= static_cast<int>(cx + 1.5 * rx) + 1; ++x) {
            if (x < 0 || y < 0 || x >= img.width() || y >= img.height()) continue;
            const double d = std::hypot((x - cx) / rx, (y - cy) / ry);
            put(img, x, y, scale(get(img, x, y), 1.0 - strength * smoothstep(1.4, 0.5, d)));
        }
}

// Çam silueti: beş dal katlı üçgen, her katın altı en geniş yer. Kar ve doku için konum bilgisi de döner.
struct PineHit {
    bool inside = false;
    double height = 0.0; // 0 = taban, 1 = tepe
    double tier = 0.0;   // dal katının içinde: 0 = katın altı, 1 = üstü
    double edge = 0.0;   // dış kenara uzaklık (piksel)
};

PineHit pineTree(double x, double y, double cx, double base, double height) {
    const double a = (base - y) / height;
    if (a < 0.0 || a > 1.0) return {};
    const double tier = a * 5.0 - std::floor(a * 5.0);
    const double half = height * 0.24 * (1.0 - a) * (0.55 + 0.45 * (1.0 - tier)) + 0.8;
    const double edge = half - std::abs(x - cx);
    if (edge <= 0.0) return {};
    return {true, a, tier, edge};
}

// Taban çizgisi üzerinde sık çam sırası: konum ve boy tohuma göre oynar, komşu ağaçlar örtüşür.
PineHit pineAt(double x, double y, double base, double size, unsigned seed) {
    const double spacing = size * 0.42;
    const int t = static_cast<int>(std::floor(x / spacing));
    PineHit best;
    for (int j = t - 2; j <= t + 2; ++j) {
        const double cx = (j + 0.5 + 0.7 * (hash2(j, 1, seed) - 0.5)) * spacing;
        const PineHit hit = pineTree(x, y, cx, base, size * (0.55 + 0.7 * hash2(j, 2, seed)));
        if (hit.inside && (!best.inside || hit.edge > best.edge)) best = hit;
    }
    return best;
}

// ---------------------------------------------------------------- sahneler

Image coins() {
    const int w = 960;
    const int h = 640;
    Image img(w, h, 3);
    // Ahşap masa: dalgalı damarlar + fraktal doku, sol üstten gelen ışık.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double grain = 0.5 + 0.5 * std::sin((y + 22.0 * fbm(x / 70.0, y / 14.0, 3)) * 0.11);
            const double texture = fbm(x / 9.0, y / 3.0, 7, 3);
            Color c = mix(Color{58, 36, 24}, Color{112, 74, 46}, 0.25 + 0.45 * grain + 0.3 * texture);
            const double light = 0.72 + 0.28 * (1.0 - std::hypot(x - 200.0, y - 120.0) / 1000.0);
            put(img, x, y, scale(c, light));
        }
    struct Coin {
        double x, y, r;
        bool gold;
    };
    const std::vector<Coin> list{{150, 150, 58, true},  {330, 120, 44, false}, {520, 160, 62, true},
                                 {730, 130, 40, false}, {860, 260, 50, true},  {170, 400, 46, false},
                                 {360, 330, 54, true},  {560, 420, 48, false}, {760, 470, 58, true},
                                 {330, 540, 40, false}, {110, 560, 36, true}};
    // Gölgeler önce (paralar sonra üstüne çizilir).
    for (const Coin& c : list)
        for (int y = static_cast<int>(c.y - c.r - 30); y <= c.y + c.r + 40; ++y)
            for (int x = static_cast<int>(c.x - c.r - 30); x <= c.x + c.r + 40; ++x) {
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                const double d = std::hypot(x - c.x - 9.0, y - c.y - 11.0);
                const double shade = 1.0 - 0.5 * smoothstep(c.r + 16.0, c.r - 6.0, d);
                put(img, x, y, scale(get(img, x, y), shade));
            }
    for (const Coin& c : list) {
        const Color metal = c.gold ? Color{214, 174, 86} : Color{198, 200, 206};
        for (int y = static_cast<int>(c.y - c.r - 2); y <= c.y + c.r + 2; ++y)
            for (int x = static_cast<int>(c.x - c.r - 2); x <= c.x + c.r + 2; ++x) {
                const double dist = std::hypot(x - c.x, y - c.y);
                const double cover = clamp01(c.r + 0.5 - dist); // kenar yumuşatma
                if (cover <= 0.0) continue;
                const double nx = (x - c.x) / c.r;
                const double ny = (y - c.y) / c.r;
                const double rr = dist / c.r;
                double l = 0.98 + 0.16 * (-0.6 * nx - 0.8 * ny);                       // ışık sol üstten
                if (rr > 0.86) l *= 0.9 + 0.1 * std::cos((rr - 0.86) * 40.0);           // kenar halkası
                if (std::abs(rr - 0.7) < 0.03) l *= 0.95;                                // kabartma çizgisi
                l += 0.06 * (fbm(x / 6.0, y / 6.0, 11, 2) - 0.5);                        // aşınma
                l += 0.22 * std::exp(-((nx + 0.38) * (nx + 0.38) + (ny + 0.38) * (ny + 0.38)) / 0.04); // parıltı
                blend(img, x, y, scale(metal, std::max(l, 0.86)), cover);
            }
    }
    return ops::addNoise(ops::gaussianBlur(img, 0.6), ops::NoiseType::Gaussian, 3.0, 21);
}

Image document() {
    const int w = 900;
    const int h = 1100;
    Image img(w, h, 3);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double fiber = fbm(x / 3.0, y / 3.0, 5, 2) - 0.5;
            put(img, x, y, Color{238 + 6 * fiber, 234 + 6 * fiber, 222 + 6 * fiber});
        }
    const Color ink{30, 32, 44};
    const int s = 3; // 1 harf birimi = 3 piksel → hücre 18 × 30
    drawText(img, 60, 70, "GÖRÜNTÜ İŞLEME - PROJE NOTLARI", 4, ink, 0.95);
    for (int x = 60; x < w - 60; ++x)
        for (int t = 0; t < 4; ++t) blend(img, x, 128 + t, ink, 0.9);
    const std::vector<std::string_view> lines{
        "BU SAYFA TELEFONLA ÇEKİLMİŞ GİBİ GÖLGELİ VE",
        "EĞİK IŞIKLI BİR BELGEDİR. BELGE TARAMA",
        "ZİNCİRİ GRİ TONLAMA, GAUSS BULANIKLIĞI VE",
        "UYARLAMALI EŞİK ADIMLARIYLA SAYFAYI TEMİZ",
        "SİYAH-BEYAZ TARAMAYA ÇEVİRİR.",
        "",
        "TEK BİR EŞİK GÖLGELİ BÖLGEYİ KARARTIR; YEREL",
        "ORTALAMA İSE IŞIK DEĞİŞİMİNİ İZLER.",
        "",
        "1. OTSU: SINIFLAR ARASI VARYANS EN BÜYÜK",
        "2. BAĞLI BİLEŞEN: İKİ GEÇİŞLİ BİRLEŞİM-BUL",
        "3. CANNY: ÇİFT EŞİK VE HİSTEREZİS",
        "4. HOUGH: (RHO, TETA) OY DİZİSİ",
        "5. BİLATERAL: KENARI KORUYAN YUMUŞATMA",
        "",
        "HIZ: TEK VE ÇOK İŞ PARÇACIĞI KARŞILAŞTIRILIR;",
        "SONUÇLAR RAPORDA TABLO OLARAK VERİLİR.",
        "",
        "TARİH: 04.12.2026          İMZA: ............",
    };
    int y = 180;
    for (const std::string_view line : lines) {
        drawText(img, 60, y, line, s, ink, 0.92);
        y += 44;
    }
    // Küçük tablo kutusu
    for (int x = 60; x <= 560; ++x)
        for (const int yy : {1030, 1031, 1066, 1067}) blend(img, x, yy, ink, 0.85);
    for (int yy = 1030; yy <= 1067; ++yy)
        for (const int xx : {60, 61, 280, 281, 559, 560}) blend(img, xx, yy, ink, 0.85);
    drawText(img, 72, 1036, "FİLTRE: 39", 3, ink, 0.9);
    drawText(img, 292, 1036, "KATEGORİ: 10", 3, ink, 0.9);

    // Işık: sağ üst aydınlık, sol alt köşe elin gölgesinde; ortada kâğıdın kıvrım çizgisi.
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px) {
            const double u = static_cast<double>(px) / w;
            const double v = static_cast<double>(py) / h;
            double light = 0.40 + 0.60 * smoothstep(0.05, 0.95, 0.55 * u + 0.45 * (1.0 - v) + 0.12 * (fbm(u * 3, v * 3, 9) - 0.5));
            light *= 1.0 - 0.05 * std::exp(-std::pow((py - 0.52 * h) / 10.0, 2.0)); // kıvrım
            light *= 0.96 + 0.04 * std::cos(u * std::numbers::pi);                   // hafif kavis
            put(img, px, py, scale(get(img, px, py), light));
        }
    return ops::addNoise(ops::gaussianBlur(img, 0.8), ops::NoiseType::Gaussian, 3.0, 13);
}

Image landscape() {
    const int w = 960;
    const int h = 640;
    Image img(w, h, 3);
    const auto farRidge = [](double x) { return 300.0 - 110.0 * fbm(x / 260.0, 0.5, 31); };
    const auto nearRidge = [](double x) { return 395.0 - 130.0 * (fbm(x / 170.0, 3.5, 47) - 0.25); };
    const auto ground = [](double x) { return 440.0 + 12.0 * std::sin(x / 95.0); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Color c = mix(Color{62, 120, 205}, Color{196, 218, 240}, smoothstep(0.0, 330.0, y)); // gökyüzü
            const double cloud = smoothstep(0.58, 0.78, fbm(x / 190.0, y / 55.0, 17)) * smoothstep(300.0, 120.0, y);
            c = mix(c, Color{250, 250, 252}, 0.85 * cloud);
            const double sun = std::hypot(x - 730.0, y - 115.0);
            c = mix(c, Color{255, 246, 214}, std::exp(-sun / 70.0) * 0.6);
            if (sun < 40.0) c = mix(c, Color{255, 248, 222}, clamp01(40.5 - sun));
            if (y > farRidge(x)) c = mix(Color{118, 132, 168}, Color{150, 165, 195}, 0.4 * fbm(x / 30.0, y / 30.0, 5));
            if (y > nearRidge(x)) {
                const double t = fbm(x / 40.0, y / 40.0, 8);
                c = mix(Color{58, 88, 72}, Color{86, 118, 86}, t);
            }
            if (y > ground(x)) {
                const double t = fbm(x / 25.0, y / 8.0, 12, 3);
                c = mix(Color{92, 152, 62}, Color{52, 108, 42}, smoothstep(440.0, 640.0, y) * 0.7 + 0.3 * t);
            }
            put(img, x, y, c);
        }
    // Ev: duvar, çatı, kapı, pencere
    for (int y = 420; y <= 500; ++y)
        for (int x = 600; x <= 710; ++x) put(img, x, y, Color{214, 192, 160});
    for (int y = 360; y < 420; ++y) {
        const double half = (y - 360) * 66.0 / 60.0;
        for (int x = static_cast<int>(655 - half); x <= 655 + half; ++x) put(img, x, y, Color{150, 58, 46});
    }
    for (int y = 450; y <= 500; ++y)
        for (int x = 640; x <= 664; ++x) put(img, x, y, Color{96, 62, 40});
    for (int y = 436; y <= 462; ++y)
        for (int x = 676; x <= 700; ++x) put(img, x, y, (x == 688 || y == 449) ? Color{214, 192, 160} : Color{120, 170, 210});
    // Ağaç: gövde ve yuvarlak taç
    for (int y = 400; y <= 480; ++y)
        for (int x = 190; x <= 206; ++x) put(img, x, y, Color{98, 66, 42});
    for (int y = 320; y <= 420; ++y)
        for (int x = 150; x <= 250; ++x) {
            const double d = std::hypot(x - 198.0, y - 368.0);
            if (d > 46.0) continue;
            const double t = fbm(x / 9.0, y / 9.0, 23, 3);
            blend(img, x, y, mix(Color{38, 92, 40}, Color{78, 140, 60}, t), clamp01(46.5 - d));
        }
    return img;
}

Image road() {
    const int w = 960;
    const int h = 600;
    const double horizon = 250.0;
    Image img(w, h, 3);
    const auto edgeX = [&](double y, double bottomX) { // perspektif: yatay çizgiden alta doğru açılır
        const double t = (y - horizon) / (h - horizon);
        return 480.0 + (bottomX - 480.0) * t;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Color c;
            if (y < horizon) {
                c = mix(Color{88, 140, 210}, Color{200, 220, 238}, smoothstep(0.0, horizon, y));
            } else {
                const double t = fbm(x / 14.0, y / 5.0, 41, 3);
                c = mix(Color{80, 132, 58}, Color{58, 104, 44}, t);
                const double left = edgeX(y, 40.0);
                const double right = edgeX(y, 920.0);
                if (x >= left && x <= right) c = scale(Color{86, 86, 92}, 0.9 + 0.2 * fbm(x / 3.0, y / 3.0, 3, 2));
            }
            put(img, x, y, c);
        }
    // Şerit çizgileri: iki kenar düz, orta kesikli; kalınlık uzaklıkla incelir.
    for (int y = static_cast<int>(horizon) + 4; y < h; ++y) {
        const double t = (y - horizon) / (h - horizon);
        const double half = 0.6 + 7.0 * t;
        const auto mark = [&](double cx) {
            for (int x = static_cast<int>(cx - half - 1); x <= cx + half + 1; ++x)
                blend(img, x, y, Color{240, 240, 232}, clamp01(half + 0.5 - std::abs(x - cx)));
        };
        mark(edgeX(y, 110.0));
        mark(edgeX(y, 850.0));
        const double z = 1.0 / std::max(t, 0.02); // derinlik: kesikler uzakta sıklaşır
        if (std::fmod(z * 3.0, 2.0) < 1.0) mark(edgeX(y, 480.0));
    }
    return ops::addNoise(ops::gaussianBlur(img, 0.6), ops::NoiseType::Gaussian, 3.0, 5);
}

// Floresan mikroskop: koyu zeminde 26 yeşil hücre, mavi çekirdekler. Bölünmekte olan iki çift ince bir
// köprüyle bağlı (eşikte tek leke; "açma" köprüyü siler), bir çift iç içe geçmiş (açma ayıramaz, aşındırma
// gerekir). Birkaç parlak toz zerresi "en küçük alan" ile elenir.
Image cells() {
    const int w = 800;
    const int h = 600;
    struct Cell {
        double x, y, r, angle, stretch, bright;
    };
    std::vector<Cell> list;
    std::vector<std::array<Point, 2>> bridges;
    const auto pair = [&](double x, double y, double r1, double r2, double angle, double gap) {
        const double ux = std::cos(angle);
        const double uy = std::sin(angle);
        const double d1 = (r1 + r2 + gap) * r1 / (r1 + r2); // merkezlerin ortadan uzaklığı
        const double d2 = (r1 + r2 + gap) * r2 / (r1 + r2);
        list.push_back({x - d1 * ux, y - d1 * uy, r1, angle, 0.9, 0.95});
        list.push_back({x + d2 * ux, y + d2 * uy, r2, angle + 0.4, 0.88, 0.85});
        if (gap > 0.0) bridges.push_back({{{x - (d1 - 0.7 * r1) * ux, y - (d1 - 0.7 * r1) * uy},
                                           {x + (d2 - 0.7 * r2) * ux, y + (d2 - 0.7 * r2) * uy}}});
    };
    pair(600, 130, 25, 22, 0.35, 12.0);  // köprülü
    pair(190, 470, 27, 23, 1.2, 12.0);   // köprülü
    pair(470, 360, 23, 24, 2.4, -0.1 * (23 + 24)); // iç içe
    for (int i = 0; list.size() < 26 && i < 5000; ++i) {
        const Cell c{50 + 700 * hash2(i, 1, 91), 50 + 500 * hash2(i, 2, 91), 19 + 14 * hash2(i, 3, 91),
                     kPi * hash2(i, 4, 91),     0.7 + 0.25 * hash2(i, 5, 91), 0.65 + 0.35 * hash2(i, 6, 91)};
        if (std::all_of(list.begin(), list.end(),
                        [&](const Cell& o) { return std::hypot(c.x - o.x, c.y - o.y) > 1.25 * (c.r + o.r); }))
            list.push_back(c);
    }

    // Işık birikir (floresan toplamalıdır): önce tampon, sonra zeminle birlikte görüntüye.
    std::vector<Color> light(static_cast<std::size_t>(w) * h, Color{0, 0, 0});
    const auto add = [&](int x, int y, const Color& c) {
        Color& p = light[static_cast<std::size_t>(y) * w + x];
        for (std::size_t k = 0; k < 3; ++k) p[k] += c[k];
    };
    const Color green{60, 230, 110};
    const Color blue{70, 120, 255};
    for (std::size_t i = 0; i < list.size(); ++i) {
        const Cell& c = list[i];
        const auto id = static_cast<int>(i);
        const double ca = std::cos(c.angle);
        const double sa = std::sin(c.angle);
        const double phase = 2.0 * kPi * hash2(id, 7, 93);
        const double nx = c.x + 0.18 * c.r * std::cos(phase); // çekirdek merkezi
        const double ny = c.y + 0.18 * c.r * std::sin(phase);
        const int reach = static_cast<int>(c.r * 1.3) + 2;
        for (int y = std::max(0, static_cast<int>(c.y) - reach); y <= std::min(h - 1, static_cast<int>(c.y) + reach); ++y)
            for (int x = std::max(0, static_cast<int>(c.x) - reach); x <= std::min(w - 1, static_cast<int>(c.x) + reach); ++x) {
                const double dx = x - c.x;
                const double dy = y - c.y;
                const double u = dx * ca + dy * sa;
                const double v = (-dx * sa + dy * ca) / c.stretch;
                const double theta = std::atan2(v, u);
                const double wobble = 1.0 + 0.06 * std::sin(3.0 * theta + phase) + 0.04 * std::sin(5.0 * theta + 2.0 * phase);
                const double rr = std::hypot(u, v) / (c.r * wobble);
                if (rr > 1.15) continue;
                const double texture = 0.8 + 0.4 * (fbm(x / 4.0, y / 4.0, 61, 3) - 0.5);
                const double cyto = smoothstep(1.0, 0.8, rr) * (0.45 + 0.55 * std::exp(-1.5 * rr * rr)) * texture;
                const double dn = std::hypot(x - nx, y - ny) / (0.42 * c.r);
                const double nucleus = smoothstep(1.0, 0.7, dn) * (0.8 + 0.4 * (fbm(x / 3.0, y / 3.0, 67, 3) - 0.5));
                const Color glow = scale(green, cyto * (1.0 - 0.6 * nucleus) * c.bright);
                const Color dna = scale(blue, nucleus * c.bright);
                add(x, y, {glow[0] + dna[0], glow[1] + dna[1], glow[2] + dna[2]});
            }
    }
    for (const auto& [a, b] : bridges) { // bölünen hücreler arasında ince sitoplazma köprüsü
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double len2 = dx * dx + dy * dy;
        for (int y = static_cast<int>(std::min(a.y, b.y)) - 4; y <= static_cast<int>(std::max(a.y, b.y)) + 4; ++y)
            for (int x = static_cast<int>(std::min(a.x, b.x)) - 4; x <= static_cast<int>(std::max(a.x, b.x)) + 4; ++x) {
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                const double t = std::clamp(((x - a.x) * dx + (y - a.y) * dy) / len2, 0.0, 1.0);
                const double d = std::hypot(x - a.x - t * dx, y - a.y - t * dy);
                add(x, y, scale(green, 0.8 * std::exp(-d * d / 2.4)));
            }
    }
    for (int i = 0; i < 12; ++i) { // toz zerreleri
        const double x = 20 + 760 * hash2(i, 11, 95);
        const double y = 20 + 560 * hash2(i, 12, 95);
        const double r = 1.2 + 1.6 * hash2(i, 13, 95);
        for (int py = static_cast<int>(y) - 5; py <= static_cast<int>(y) + 5; ++py)
            for (int px = static_cast<int>(x) - 5; px <= static_cast<int>(x) + 5; ++px)
                if (px >= 0 && py >= 0 && px < w && py < h)
                    add(px, py, scale(Color{120, 255, 150}, 0.85 * smoothstep(r + 1.0, r - 0.5, std::hypot(px - x, py - y))));
    }
    Image img(w, h, 3);
    paint(img, [&](int x, int y) {
        const double haze = fbm(x / 140.0, y / 140.0, 97); // mikroskobun düzensiz aydınlatması
        const Color& l = light[static_cast<std::size_t>(y) * w + x];
        return Color{6 + 8 * haze + l[0], 8 + 10 * haze + l[1], 14 + 14 * haze + l[2]};
    });
    // Sayım gürültüsü ışıkla artar: hücrelerde belirgin, karanlık zeminde yok (PNG de küçük kalır).
    img = ops::gaussianBlur(img, 0.8);
    paint(img, [&](int x, int y) {
        const Color c = get(img, x, y);
        const double amp = 7.0 * smoothstep(12.0, 70.0, imglib::luminance(c[0], c[1], c[2]));
        const double n = amp * (hash2(x, y, 98) + hash2(x, y, 99) - 1.0);
        return Color{c[0] + n, c[1] + n, c[2] + n};
    });
    return img;
}

// Gece şehir silueti: yıldızlar, hilal, pencereleri yanan iki sıra bina ve dalgalı suda yansımaları.
Image nightCity() {
    const int w = 1280;
    const int h = 720;
    const int water = 560;
    struct Building {
        int x0, x1, top;
        unsigned seed;
    };
    std::array<std::vector<Building>, 2> rows; // 0: uzaktaki soluk sıra, 1: öndeki koyu sıra
    std::array<std::vector<int>, 2> owner;     // sütun → o sütunu kaplayan bina
    for (std::size_t layer = 0; layer < 2; ++layer) {
        const int l = static_cast<int>(layer);
        int x = -30 + 17 * l;
        for (int k = 0; x < w; ++k) {
            const int bw = 44 + static_cast<int>(76 * hash2(k, l, 301));
            const double b = hash2(k, l + 5, 303);
            const int bh = layer == 0 ? 170 + static_cast<int>(250 * b) : 70 + static_cast<int>(200 * b);
            rows[layer].push_back({x, x + bw, water - bh, static_cast<unsigned>(k * 31 + l * 977)});
            x += bw + (layer == 0 ? 3 : 8 + static_cast<int>(26 * hash2(k, 9, 305)));
        }
        owner[layer].assign(static_cast<std::size_t>(w), -1);
        for (std::size_t i = 0; i < rows[layer].size(); ++i)
            for (int c = std::max(rows[layer][i].x0, 0); c < std::min(rows[layer][i].x1, w); ++c)
                owner[layer][static_cast<std::size_t>(c)] = static_cast<int>(i);
    }
    const auto facade = [](const Building& b, std::size_t layer, int x, int y) {
        const bool far = layer == 0;
        const Color wall = far ? Color{24, 28, 50} : Color{13, 14, 24};
        const int cw = far ? 10 : 14; // pencere ızgarası hücresi
        const int ch = far ? 13 : 18;
        const int lx = x - b.x0 - 6;
        const int ly = y - b.top - 8;
        if (lx < 0 || ly < 0 || x >= b.x1 - 6 || lx % cw >= (far ? 5 : 7) || ly % ch >= (far ? 7 : 10)) return wall;
        const int col = lx / cw;
        const int row = ly / ch;
        if (hash2(col, row, b.seed) > (far ? 0.30 : 0.38)) return mix(wall, Color{40, 44, 60}, 0.5); // sönük
        const Color lamp = hash2(col, row, b.seed + 7) < 0.8 ? Color{255, 204, 128} : Color{196, 220, 255};
        return scale(lamp, (far ? 0.55 : 0.75) + 0.25 * hash2(col, row, b.seed + 13));
    };
    Image img(w, h, 3);
    paintRows(img, 0, water, [&](int x, int y) {
        const double t = static_cast<double>(y) / water;
        Color c = mix(Color{5, 8, 26}, Color{30, 28, 70}, smoothstep(0.0, 0.7, t));
        c = mix(c, Color{120, 72, 66}, smoothstep(0.55, 1.0, t)); // ufukta şehir ışığı
        if (hash2(x, y, 401) > 0.9982)
            c = mix(c, Color{255, 250, 240}, (0.4 + 0.6 * hash2(x, y, 403)) * smoothstep(0.75, 0.2, t));
        const double d1 = std::hypot(x - 1060.0, y - 105.0);
        const double d2 = std::hypot(x - 1074.0, y - 97.0);
        c = mix(c, Color{120, 120, 140}, 0.25 * std::exp(-d1 / 50.0));
        c = mix(c, Color{250, 244, 220}, clamp01(34.5 - d1) * clamp01(d2 - 31.5)); // hilal
        for (std::size_t layer = 0; layer < 2; ++layer) {
            const int i = owner[layer][static_cast<std::size_t>(x)];
            if (i >= 0 && y >= rows[layer][static_cast<std::size_t>(i)].top)
                c = facade(rows[layer][static_cast<std::size_t>(i)], layer, x, y);
        }
        return c;
    });
    // Kenarlardan uzaktaki en yüksek binada anten ve kırmızı uyarı ışığı.
    const Building* tall = nullptr;
    for (const Building& b : rows[0])
        if (b.x0 > 100 && b.x1 < w - 100 && (tall == nullptr || b.top < tall->top)) tall = &b;
    const double ax = (tall->x0 + tall->x1) / 2.0;
    segment(img, ax, tall->top, ax, tall->top - 60.0, 2.0, Color{34, 36, 52});
    disk(img, ax, tall->top - 62.0, 7.0, Color{255, 60, 50}, 0.25);
    disk(img, ax, tall->top - 62.0, 2.5, Color{255, 70, 60});
    // Su: üst yarının kararmış aynası. Her satır dalgayla yana kayar; ışıklar dikine uzayıp çizgi bırakır.
    paintRows(img, water, h, [&](int x, int y) {
        const double depth = static_cast<double>(y - water) / (h - water);
        const double ripple = (fbm(x / 70.0, y / 2.2, 409) - 0.5) * (5.0 + 18.0 * depth);
        const int sx = std::clamp(static_cast<int>(std::lround(x + ripple)), 0, w - 1);
        Color sum{0, 0, 0};
        for (int k = 0; k < 4; ++k) {
            const Color c = get(img, sx, std::clamp(2 * water - y - 1 - 3 * k, 0, water - 1));
            for (std::size_t j = 0; j < 3; ++j) sum[j] += c[j] / 4.0;
        }
        return mix(scale(sum, 0.6), Color{6, 10, 24}, 0.3 + 0.3 * depth);
    });
    return ops::addNoise(ops::gaussianBlur(img, 0.6), ops::NoiseType::Gaussian, 4.0, 413);
}

// Sisli göl: uzaklaştıkça soluklaşan çam katmanları, puslu güneş, kayık. Bilerek düşük kontrastlı.
Image foggyLake() {
    const int w = 1200;
    const int h = 800;
    const int shore = 540;
    const Color fog{198, 204, 208};
    struct Layer {
        double base, amp, size, haze;
        unsigned seed;
    };
    const std::array<Layer, 5> layers{{{395, 80, 22, 0.84, 501},
                                       {435, 62, 30, 0.70, 503},
                                       {470, 48, 40, 0.56, 505},
                                       {505, 34, 54, 0.42, 507},
                                       {538, 20, 72, 0.28, 509}}};
    Image img(w, h, 3);
    paintRows(img, 0, shore, [&](int x, int y) {
        Color c = mix(Color{206, 211, 216}, Color{218, 220, 220}, smoothstep(0.0, shore, y));
        c = mix(c, Color{242, 238, 224}, 0.5 * std::exp(-std::hypot(x - 860.0, y - 250.0) / 130.0)); // puslu güneş
        for (const Layer& l : layers) {
            const double ridge = l.base - l.amp * fbm(x / 260.0, l.base / 97.0, l.seed);
            if (y < ridge && !pineAt(x, y, ridge, l.size, l.seed).inside) continue;
            const Color tree = mix(Color{28, 42, 40}, Color{48, 62, 56}, fbm(x / 12.0, y / 12.0, l.seed + 1, 2));
            c = mix(tree, fog, l.haze);
        }
        const double band = smoothstep(34.0, 0.0, std::abs(y - 462.0)) * fbm(x / 280.0, 1.3, 511); // sis bandı
        return mix(c, fog, 0.5 * band);
    });
    paintRows(img, shore, h, [&](int x, int y) { // göl: dalgacıklı yansıma, öne doğru gökyüzü rengine döner
        const double depth = static_cast<double>(y - shore) / (h - shore);
        const double ripple = std::sin(y * 0.9 + 5.0 * fbm(x / 110.0, y / 9.0, 513)) * (1.0 + 5.0 * depth);
        const int sx = std::clamp(static_cast<int>(std::lround(x + ripple)), 0, w - 1);
        const int sy = std::clamp(2 * shore - y - 1, 0, shore - 1);
        const Color water = mix(get(img, sx, sy), Color{188, 196, 200}, 0.22 + 0.35 * depth);
        return scale(water, 1.0 + 0.03 * std::sin(y * 1.9 + 9.0 * fbm(x / 150.0, y / 5.0, 515)));
    });
    const auto boat = [&](double flip, double opacity) { // flip = −1: suya düşen yansıma
        const double bx = 770.0;
        const double line = 612.0;
        const auto p = [&](double dx, double dy) { return Point{bx + dx, line + flip * dy}; };
        const Color ink = mix(Color{40, 42, 48}, fog, 0.3);
        fillPolygon(img, {p(-58, -13), p(60, -13), p(44, 0), p(-46, 0)}, ink, opacity);
        fillPolygon(img, {p(-7, -13), p(7, -13), p(6, -34), p(-6, -34)}, ink, opacity);
        disk(img, bx, line - flip * 41.0, 6.5, ink, opacity);
        segment(img, bx - 3, line - flip * 26.0, bx - 52, line + flip * 4.0, 2.2, ink, opacity);
        segment(img, bx + 3, line - flip * 26.0, bx + 54, line + flip * 4.0, 2.2, ink, opacity);
    };
    boat(-1.0, 0.3);
    boat(1.0, 1.0);
    // Düşük kontrast: bütün tonlar dar bir aralığa sıkışır (kontrast germe, histogram eşitleme için).
    paint(img, [&](int x, int y) { return mix(Color{176, 181, 184}, get(img, x, y), 0.58); });
    return ops::addNoise(img, ops::NoiseType::Gaussian, 1.5, 517);
}

// HSV renk çemberi, renk çubukları, ton / doygunluk şeritleri, gri rampa ve basamaklar.
Image colorWheel() {
    const int w = 900;
    const int h = 600;
    const Color bg{34, 36, 40};
    const Color ink{206, 210, 216};
    const double cx = 250.0;
    const double cy = 268.0;
    const double radius = 205.0;
    Image img(w, h, 3);
    paint(img, [&](int x, int y) {
        const double dx = x - cx;
        const double dy = y - cy;
        const double r = std::hypot(dx, dy);
        const double cover = clamp01(radius + 0.5 - r);
        if (cover <= 0.0) return bg;
        double hue = std::atan2(-dy, dx) * 180.0 / kPi; // 0° sağda (kırmızı), saat yönünün tersine artar
        if (hue < 0.0) hue += 360.0;
        return mix(bg, hsv(hue, std::min(r / radius, 1.0), 1.0), cover);
    });
    drawText(img, 142, 500, "RENK ÇEMBERİ (HSV)", 2, ink, 1.0);
    const int x0 = 500;
    const int x1 = 860;
    const auto strip = [&](int top, int bottom, const auto& colorAt) {
        for (int x = x0; x < x1; ++x)
            fillRect(img, x, top, x + 1, bottom, colorAt(static_cast<double>(x - x0) / (x1 - x0 - 1)));
    };
    drawText(img, x0, 24, "RENK ÇUBUKLARI", 2, ink, 1.0);
    const std::array<Color, 8> bars{{{255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0},
                                     {255, 0, 255}, {255, 0, 0}, {0, 0, 255}, {0, 0, 0}}};
    for (std::size_t i = 0; i < bars.size(); ++i) {
        const int left = x0 + 45 * static_cast<int>(i);
        fillRect(img, left, 48, left + 45, 168, bars[i]);
    }
    drawText(img, x0, 184, "TON (H)", 2, ink, 1.0);
    strip(208, 244, [](double t) { return hsv(360.0 * t, 1.0, 1.0); });
    drawText(img, x0, 260, "DOYGUNLUK (S)", 2, ink, 1.0);
    strip(284, 320, [](double t) { return hsv(210.0, t, 1.0); });
    drawText(img, x0, 336, "GRİ RAMPA", 2, ink, 1.0);
    strip(360, 396, [](double t) { return gray(255.0 * t); });
    drawText(img, x0, 412, "16 BASAMAK", 2, ink, 1.0);
    for (int i = 0; i < 16; ++i) fillRect(img, x0 + 360 * i / 16, 436, x0 + 360 * (i + 1) / 16, 472, gray(17.0 * i));
    drawText(img, x0, 488, "SOLUK TONLAR", 2, ink, 1.0);
    for (int i = 0; i < 12; ++i) fillRect(img, x0 + 30 * i, 512, x0 + 30 * (i + 1), 548, hsv(30.0 * i, 0.4, 0.85));
    return img;
}

// Çözünürlük test deseni: bölge levhası, Siemens yıldızı, çizgi grupları, dama tahtaları, gri basamaklar,
// eğik kenar. Küçültme / döndürme / keskinleştirmenin izini en açık bu desenler gösterir.
Image testChart() {
    const int w = 1024;
    const int h = 768;
    Image img(w, h, 3, 128);
    // Bölge levhası: halkaların sıklığı dışa doğru artar (kenarda ≈ 0,46 devir/piksel). En yakın komşuyla
    // küçültünce ortada olmayan "hayalet" halkalar (örtüşme) belirir.
    paintRows(img, 20, 492, [&](int x, int y) {
        if (x < 20 || x >= 492) return get(img, x, y);
        const double r = std::hypot(x - 256.0, y - 256.0);
        return mix(gray(128), gray(127.5 + 127.5 * std::cos(kPi * r * r / 512.0)), clamp01(236.5 - r));
    });
    paintRows(img, 14, 388, [&](int x, int y) { // Siemens yıldızı: 24 çift ışın, merkeze doğru incelir
        const double r = std::hypot(x - 768.0, y - 200.0);
        if (x < 578 || x >= 958 || r > 181.0) return get(img, x, y);
        int white = 0;
        for (int sy = 0; sy < 4; ++sy)
            for (int sx = 0; sx < 4; ++sx)
                white += std::sin(24.0 * std::atan2(y - 200.375 + 0.25 * sy, x - 768.375 + 0.25 * sx)) > 0.0 ? 1 : 0;
        return mix(gray(128), gray(255.0 * white / 16.0), clamp01(180.5 - r));
    });
    fillRect(img, 532, 408, 1004, 552, gray(250)); // çizgi grupları: 1–8 piksel genişlikte dörder çubuk
    int bx = 556;
    for (const int b : {1, 2, 3, 4, 6, 8}) {
        for (int k = 0; k < 4; ++k) fillRect(img, bx + 2 * k * b, 424, bx + 2 * k * b + b, 512, gray(10));
        drawText(img, bx + 7 * b / 2 - 5, 520, std::to_string(b), 2, gray(10), 1.0);
        bx += 7 * b + 44;
    }
    for (int y = 532; y < 748; ++y) { // dama tahtaları: 24 ve 2 piksellik kareler
        for (int x = 24; x < 240; ++x) put(img, x, y, gray(((x - 24) / 24 + (y - 532) / 24) % 2 == 0 ? 250 : 10));
        for (int x = 272; x < 488; ++x) put(img, x, y, gray(((x - 272) / 2 + (y - 532) / 2) % 2 == 0 ? 250 : 10));
    }
    fillRect(img, 530, 578, 1006, 642, gray(10)); // gri basamaklar (çerçeve: ortadaki 128 zeminde kaybolmasın)
    for (int i = 0; i <= 10; ++i) fillRect(img, 532 + 472 * i / 11, 580, 532 + 472 * (i + 1) / 11, 640, gray(25.5 * i));
    const double slope = std::tan(5.0 * kPi / 180.0); // eğik kenar (≈ 5°): keskinlik ölçümünün klasik deseni
    for (int y = 660; y < 748; ++y)
        for (int x = 532; x < 752; ++x) {
            int white = 0;
            for (int s = 0; s < 4; ++s) white += x - 0.375 + 0.25 * s - 642.0 > (y - 704.0) * slope ? 1 : 0;
            put(img, x, y, gray(10.0 + 240.0 * white / 4.0));
        }
    drawText(img, 772, 664, "TEST DESENİ", 3, gray(240), 1.0);
    drawText(img, 772, 708, "1024 X 768", 2, gray(240), 1.0);
    return img;
}

// Odak dışı çekilmiş yol levhası: yazı okunuyor ama bulanık → keskinleştirme denemeleri.
Image blurrySign() {
    const int w = 900;
    const int h = 600;
    Image img(w, h, 3);
    paint(img, [&](int x, int y) {
        if (y > 470) return mix(Color{124, 120, 112}, Color{96, 92, 86}, fbm(x / 8.0, y / 4.0, 605)); // kaldırım
        Color c = mix(Color{40, 82, 40}, Color{98, 140, 64}, fbm(x / 60.0, y / 60.0, 601)); // yapraklar
        const double gap = smoothstep(0.62, 0.7, fbm(x / 35.0, y / 35.0, 603)) * smoothstep(420.0, 80.0, y);
        return mix(c, Color{214, 228, 240}, gap); // aralardan gökyüzü
    });
    for (int y = 380; y < h; ++y) // direk: silindir gölgesi
        for (int x = 438; x < 462; ++x)
            put(img, x, y, scale(Color{150, 154, 160}, 0.7 + 0.45 * std::sin((x - 437.5) / 24.0 * kPi)));
    roundedRect(img, 220, 110, 680, 390, 18, Color{236, 240, 244});
    roundedRect(img, 230, 120, 670, 380, 12, Color{24, 70, 160});
    drawText(img, 270, 150, "YAVAŞ", 12, Color{246, 248, 250}, 1.0);
    drawText(img, 270, 290, "OKUL BÖLGESİ", 5, Color{246, 248, 250}, 1.0);
    return ops::gaussianBlur(img, 2.4);
}

// Natürmort: keten örtüde elmalar, portakal, limon, üzüm, kiraz ve bir yaprak; sol üstten ışık.
Image fruits() {
    const int w = 1024;
    const int h = 768;
    const double table = 330.0;
    Image img(w, h, 3);
    paint(img, [&](int x, int y) {
        if (y < table) { // duvar: sıcak, koyu; sol üstte pencere ışığı
            const double l = 0.72 + 0.4 * smoothstep(900.0, 0.0, std::hypot(x - 240.0, y + 120.0));
            return scale(mix(Color{66, 58, 50}, Color{92, 80, 66}, fbm(x / 220.0, y / 220.0, 701)), l);
        }
        const double weave = std::sin(x * 1.7) * std::sin(y * 1.7); // keten dokusu
        const double fold = fbm(x / 170.0, y / 46.0, 703);          // örtü kıvrımları
        return scale(Color{228, 218, 198}, 0.74 + 0.24 * smoothstep(table, h, y) + 0.1 * (fold - 0.5) + 0.025 * weave);
    });
    for (int y = static_cast<int>(table); y < table + 26; ++y) // duvarın dibinde gölge
        for (int x = 0; x < w; ++x) put(img, x, y, scale(get(img, x, y), 0.7 + 0.3 * smoothstep(table, table + 26, y)));
    softShadow(img, 332, 470, 118, 30, 0.45); // üzüm
    softShadow(img, 676, 498, 86, 24, 0.5);   // yeşil elma
    softShadow(img, 506, 556, 94, 26, 0.55);  // kırmızı elma
    softShadow(img, 846, 590, 86, 24, 0.5);   // portakal
    softShadow(img, 326, 632, 96, 22, 0.45);  // limon
    softShadow(img, 616, 676, 52, 14, 0.4);   // kirazlar

    const std::array<int, 4> counts{4, 4, 3, 2}; // üzüm salkımı: üst sıradan alta, öndekiler sonra
    for (int row = 0; row < 4; ++row) {
        const int n = counts[static_cast<std::size_t>(row)];
        for (int i = 0; i < n; ++i) {
            const double gx = 300.0 + (i - (n - 1) / 2.0) * 38.0 + 6.0 * (hash2(row, i, 711) - 0.5);
            const double gy = 392.0 + row * 31.0 + 5.0 * (hash2(row, i, 713) - 0.5);
            const Color tone = mix(Color{78, 34, 98}, Color{108, 50, 120}, hash2(row, i, 715));
            shadedBlob(img, gx, gy, 21.0, 21.0, 0.0, 0.55,
                       [&](int x, int y) { return scale(tone, 0.9 + 0.2 * fbm(x / 4.0, y / 4.0, 717, 2)); });
        }
    }
    segment(img, 300, 382, 292, 346, 4.0, Color{96, 74, 46});
    shadedBlob(img, 640, 432, 72, 70, 0.0, 0.35, [](int x, int y) { // yeşil elma, benekli
        return scale(Color{150, 188, 62}, 1.0 - 0.1 * smoothstep(0.62, 0.8, fbm(x / 3.0, y / 3.0, 721, 2)));
    });
    ellipse(img, 640, 370, 14, 6, 0.0, Color{100, 130, 40}, 0.5);
    segment(img, 640, 372, 650, 342, 5.0, Color{92, 66, 40});
    shadedBlob(img, 470, 484, 82, 78, 0.0, 0.45, [](int x, int y) { // kırmızı elma, sarımsı çizgili
        return mix(Color{172, 26, 36}, Color{222, 150, 64}, 0.4 * smoothstep(0.5, 0.8, fbm(x / 8.0, y / 40.0, 723)));
    });
    ellipse(img, 470, 414, 16, 6, 0.0, Color{110, 20, 26}, 0.5);
    segment(img, 470, 416, 462, 384, 5.0, Color{92, 66, 40});
    shadedBlob(img, 812, 524, 74, 72, 0.0, 0.25, [](int x, int y) { // portakal, gözenekli kabuk
        return scale(Color{238, 134, 30}, 1.0 - 0.08 * fbm(x / 2.2, y / 2.2, 725, 2));
    });
    shadedBlob(img, 300, 584, 88, 58, -0.22, 0.3, [](int x, int y) { // limon
        return scale(Color{244, 212, 50}, 1.0 - 0.07 * fbm(x / 2.5, y / 2.5, 727, 2));
    });
    std::vector<Point> leaf; // iki yaydan sivri yaprak, ortasında damar
    const Point stem{690, 612};
    const Point tip{800, 660};
    const double lx = tip.x - stem.x;
    const double ly = tip.y - stem.y;
    const double len = std::hypot(lx, ly);
    for (int side : {1, -1})
        for (int i = 0; i <= 24; ++i) {
            const double t = side > 0 ? i / 24.0 : 1.0 - i / 24.0;
            const double half = side * 26.0 * std::sin(kPi * t);
            leaf.push_back({stem.x + lx * t - ly / len * half, stem.y + ly * t + lx / len * half});
        }
    fillPolygon(img, leaf, Color{64, 122, 52});
    segment(img, stem.x, stem.y, tip.x, tip.y, 2.0, Color{120, 170, 90});
    segment(img, 580, 628, 612, 560, 3.0, Color{98, 124, 54}); // kiraz sapları
    segment(img, 632, 640, 612, 560, 3.0, Color{98, 124, 54});
    shadedBlob(img, 580, 640, 20, 19, 0.0, 0.8, [](int, int) { return Color{150, 14, 30}; });
    shadedBlob(img, 632, 652, 20, 19, 0.0, 0.8, [](int, int) { return Color{140, 12, 28}; });
    return ops::addNoise(ops::gaussianBlur(img, 0.7), ops::NoiseType::Gaussian, 2.5, 729);
}

// Az ışıkta çekilmiş gibi: aynı sahne beşte bir pozlama, biraz mavi kayma ve yüksek ISO gürültüsü.
Image underexposed(const Image& src) {
    Image out(src.width(), src.height(), 3);
    paint(out, [&](int x, int y) {
        const Color c = get(src, x, y);
        return Color{c[0] * 0.2, c[1] * 0.21, c[2] * 0.24};
    });
    return ops::addNoise(out, ops::NoiseType::Gaussian, 4.5, 731);
}

// 32 × 32 piksel sanatı fotoğraf makinesi simgesi, saydam zeminde (RGBA).
Image pixelIcon() {
    const int n = 32;
    Image img(n, n, 4);
    const auto px = [&](int x, int y, const Color& c) {
        if (x < 0 || y < 0 || x >= n || y >= n) return;
        put(img, x, y, c);
        img.at(x, y, 3) = 255;
    };
    const auto rect = [&](int x0, int y0, int x1, int y1, const Color& c) { // kapalı aralık
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) px(x, y, c);
    };
    const Color body{78, 84, 100};
    const Color dark{44, 48, 60};
    rect(10, 6, 16, 9, body);                 // vizör çıkıntısı
    rect(4, 9, 27, 25, body);                 // gövde
    rect(4, 9, 27, 10, Color{122, 130, 150}); // üst parlama
    rect(4, 24, 27, 25, dark);                // alt gölge
    rect(20, 7, 24, 8, Color{220, 64, 64});   // deklanşör
    rect(6, 12, 9, 14, Color{250, 222, 120}); // flaş
    for (int y = 9; y <= 25; ++y)
        for (int x = 7; x <= 24; ++x) { // objektif: halka, cam, iç cam
            const double d = std::hypot(x - 15.5, y - 17.5);
            if (d <= 7.2) px(x, y, dark);
            if (d <= 5.4) px(x, y, Color{58, 128, 206});
            if (d <= 3.0) px(x, y, Color{34, 78, 150});
        }
    for (const auto& [x, y] : std::array<std::pair<int, int>, 3>{{{12, 14}, {13, 14}, {12, 15}}})
        px(x, y, Color{210, 236, 255});
    Image out = img; // dış çizgi: saydam olup dört komşusundan biri dolu olan pikseller
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            if (img.at(x, y, 3) != 0) continue;
            const auto solid = [&](int sx, int sy) { return sx >= 0 && sy >= 0 && sx < n && sy < n && img.at(sx, sy, 3) != 0; };
            if (!solid(x - 1, y) && !solid(x + 1, y) && !solid(x, y - 1) && !solid(x, y + 1)) continue;
            put(out, x, y, Color{20, 22, 30});
            out.at(x, y, 3) = 255;
        }
    return out;
}

// Saydam zeminli yuvarlak rozet (RGBA): renk geçişli halka, RGB toplamalı renk çemberleri, yumuşak gölge.
Image sticker() {
    const int n = 480;
    const double cx = 232.0;
    const double cy = 228.0;
    const double outer = 200.0;
    const double inner = 148.0;
    const std::array<Point, 3> venn{{{cx, cy - 56.0}, {cx - 31.2, cy - 2.0}, {cx + 31.2, cy - 2.0}}};
    Image img(n, n, 4);
    imglib::parallelFor(0, n, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y)
            for (int x = 0; x < n; ++x) {
                const double d = std::hypot(x - cx, y - cy);
                const double badge = clamp01(outer + 0.5 - d);
                Color c = mix(Color{124, 58, 237}, Color{37, 99, 235}, clamp01((x + y - 120.0) / 600.0));
                c = mix(c, Color{246, 247, 250}, clamp01(inner + 6.5 - d) * clamp01(d - inner + 0.5)); // ince halka
                Color core{22, 24, 32}; // her daire kendi kanalını yakar: kesişimler sarı, camgöbeği, eflatun, beyaz
                for (std::size_t k = 0; k < 3; ++k) core[k] += 255.0 * clamp01(58.5 - std::hypot(x - venn[k].x, y - venn[k].y));
                c = mix(c, core, clamp01(inner + 0.5 - d));
                const double shadow = 0.42 * smoothstep(outer + 16.0, outer - 12.0, std::hypot(x - cx - 8.0, y - cy - 12.0));
                const double alpha = badge + shadow * (1.0 - badge); // rozet gölgenin üstünde ("over" birleştirme)
                put(img, x, y, alpha > 0.0 ? scale(c, badge / alpha) : Color{0, 0, 0});
                img.at(x, y, 3) = imglib::saturateByte(255.0 * alpha);
            }
    });
    drawText(img, 160, 296, "IMAGELAB", 3, Color{240, 242, 248}, 1.0);
    return img;
}

// Ay yüzeyi, gri tonlu (1 kanal): kraterli yükseklik alanı, koyu "denizler", soldan gelen güneş ışığı.
Image moon() {
    const int n = 512;
    const double cx = 256.0;
    const double cy = 256.0;
    const double radius = 222.0;
    std::vector<double> height(static_cast<std::size_t>(n) * n, 0.0);
    const auto at = [&](int x, int y) -> double& { return height[static_cast<std::size_t>(y) * n + x]; };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) at(x, y) = 3.0 * fbm(x / 50.0, y / 50.0, 811) + 0.8 * fbm(x / 7.0, y / 7.0, 813, 3);
    for (int i = 0; i < 90; ++i) { // kraterler: çoğu küçük, birkaçı büyük ve merkez tepeli
        const double r = 3.0 + 34.0 * std::pow(hash2(i, 1, 815), 2.6);
        const double a = 2.0 * kPi * hash2(i, 2, 815);
        const double rho = (radius - r) * std::sqrt(hash2(i, 3, 815));
        const double kx = cx + rho * std::cos(a);
        const double ky = cy + rho * std::sin(a);
        const int reach = static_cast<int>(1.8 * r) + 2;
        for (int y = std::max(0, static_cast<int>(ky) - reach); y <= std::min(n - 1, static_cast<int>(ky) + reach); ++y)
            for (int x = std::max(0, static_cast<int>(kx) - reach); x <= std::min(n - 1, static_cast<int>(kx) + reach); ++x) {
                const double d = std::hypot(x - kx, y - ky) / r;
                double profile = (d < 1.0 ? d * d - 1.0 : 0.0) + 0.3 * std::exp(-std::pow((d - 1.0) / 0.22, 2.0));
                if (r > 18.0) profile += 0.35 * std::exp(-std::pow(d / 0.16, 2.0));
                at(x, y) += 0.22 * r * profile;
            }
    }
    const double ll = std::sqrt(0.8 * 0.8 + 0.22 * 0.22 + 0.56 * 0.56);
    const double lx = -0.8 / ll; // güneş solda: sağ kenar gölgede (şişkin ay evresi)
    const double ly = -0.22 / ll;
    const double lz = 0.56 / ll;
    Image img(n, n, 1);
    imglib::parallelFor(0, n, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y)
            for (int x = 0; x < n; ++x) {
                double v = hash2(x, y, 817) > 0.9993 ? 90.0 + 160.0 * hash2(x, y, 819) : 3.0; // uzay, yıldızlar
                const double cover = clamp01(radius + 0.5 - std::hypot(x - cx, y - cy));
                if (cover > 0.0) {
                    const double sx = (x - cx) / radius;
                    const double sy = (y - cy) / radius;
                    const double sz = std::sqrt(std::max(0.0, 1.0 - sx * sx - sy * sy));
                    const double gx = (at(std::min(x + 1, n - 1), y) - at(std::max(x - 1, 0), y)) / 2.0;
                    const double gy = (at(x, std::min(y + 1, n - 1)) - at(x, std::max(y - 1, 0))) / 2.0;
                    const double nx = sx - gx; // küre normaline yüzey eğimi eklenir
                    const double ny = sy - gy;
                    const double lambert =
                        std::max(0.0, (nx * lx + ny * ly + sz * lz) / std::sqrt(nx * nx + ny * ny + sz * sz));
                    const double albedo = 0.8 - 0.3 * smoothstep(0.48, 0.62, fbm(x / 150.0, y / 150.0, 821)) +
                                          0.08 * (fbm(x / 11.0, y / 11.0, 823) - 0.5);
                    v += (255.0 * albedo * std::pow(lambert, 0.75) + 4.0 - v) * cover;
                }
                img.at(x, y, 0) = imglib::saturateByte(v);
            }
    });
    return ops::addNoise(ops::gaussianBlur(img, 0.5), ops::NoiseType::Gaussian, 1.5, 825);
}

// Beyaz zeminde sekiz düz renkli şekil (BMP): sayma, kenar, Hough ve morfoloji için temiz kenarlar.
Image shapes() {
    const int w = 480;
    const int h = 320;
    Image img(w, h, 3, 248);
    disk(img, 70, 82, 46, Color{214, 48, 49});
    fillPolygon(img, regularPolygon(190, 92, 54, 3, -kPi / 2.0), Color{230, 126, 34});
    fillPolygon(img, regularPolygon(310, 84, 56, 4, kPi / 4.0 + 15.0 * kPi / 180.0), Color{196, 150, 20});
    fillPolygon(img, regularPolygon(420, 84, 48, 6, 0.0), Color{39, 174, 96});
    fillPolygon(img, starPolygon(78, 232, 56, 23, 5, -kPi / 2.0), Color{41, 98, 220});
    fillRect(img, 150, 204, 272, 262, Color{142, 68, 173});
    ellipse(img, 334, 234, 48, 30, 0.0, Color{22, 160, 160});
    fillPolygon(img, {{426, 182}, {466, 234}, {426, 286}, {386, 234}}, Color{214, 51, 132});
    return img;
}

Color snowyPine(const PineHit& p, int x, int y) {
    const double wave = 0.16 + 0.08 * std::sin(x * 0.45 + y * 0.1); // dal katlarının altında kar
    if (p.tier < wave || p.height > 0.94)
        return mix(Color{228, 234, 244}, Color{196, 208, 228}, 0.5 * fbm(x / 2.0, y / 2.0, 919, 2));
    return mix(Color{22, 44, 34}, Color{40, 66, 50}, fbm(x / 3.0, y / 3.0, 921, 2));
}

// Kış: bulutlu gök, karlı dağlar, karlı çam ormanı, bacası tüten kulübe ve yağan kar. Dosya adı Türkçe
// karakterli: yol ve kodlama desteğini dener.
Image winter() {
    const int w = 1024;
    const int h = 683;
    const auto peaks = [](double x) { // sivri tepeler: kırışık ("ridged") gürültü
        const double ridged = 1.0 - std::abs(2.0 * fbm(x / 260.0, 0.7, 901) - 1.0);
        return 345.0 - 175.0 * ridged * ridged;
    };
    const auto mountain = [&](double x) { return peaks(x) - 12.0 * (fbm(x / 40.0, 3.3, 902) - 0.5); }; // + pürüz
    const auto hill = [](double x) { return 452.0 - 40.0 * fbm(x / 210.0, 2.1, 903); };
    Image img(w, h, 3);
    paint(img, [&](int x, int y) {
        Color c = mix(Color{166, 178, 196}, Color{214, 220, 230}, smoothstep(0.0, 340.0, y));
        c = mix(c, Color{194, 200, 212}, 0.5 * smoothstep(0.45, 0.75, fbm(x / 260.0, y / 70.0, 905))); // bulutlar
        const double m = mountain(x);
        if (y >= m) {
            // Işık soldan: sırtın sağa doğru alçaldığı yüzler gölgede. Gölge zirveden aşağı doğru yumuşar;
            // gölgeli yüzlerde ince, dikine kaya şeritleri. En sonda uzaklık pusu.
            const double fall = (peaks(x + 6.0) - peaks(x - 6.0)) / 12.0; // pürüzler yüzü şeritlere bölmesin
            const double shade = smoothstep(-0.15, 0.35, fall) * smoothstep(m + 170.0, m + 10.0, y);
            const Color snow = mix(Color{242, 245, 252}, Color{168, 182, 210}, shade);
            const double rock = smoothstep(0.64, 0.8, fbm(x / 9.0, y / 34.0, 907) + 0.12 * shade) *
                                smoothstep(m + 4.0, m + 30.0, y);
            c = mix(mix(snow, Color{92, 100, 118}, rock), Color{204, 210, 222}, 0.3);
        }
        const double ground = hill(x);
        if (y >= ground) { // karla kaplı yamaç: rüzgârın biriktirdiği tümseklerde mavi gölgeler
            const double dune = fbm(x / 170.0, y / 34.0, 911);
            c = mix(Color{244, 247, 252}, Color{192, 206, 230},
                    0.55 * smoothstep(0.42, 0.7, dune) + 0.15 * (1.0 - smoothstep(ground, h, y)));
        } else if (const PineHit pine = pineAt(x, y, ground + 4.0, 58.0, 913); pine.inside) {
            c = snowyPine(pine, x, y);
        }
        for (const auto& [tx, base, size] : std::array<std::array<double, 3>, 2>{{{70, 720, 420}, {196, 700, 330}}})
            if (const PineHit big = pineTree(x, y, tx, base, size); big.inside) c = snowyPine(big, x, y); // sol önde iri çamlar
        return c;
    });
    // Kulübe: ahşap duvar, karlı çatı, yanan pencere, kapı, baca ve duman; kara düşen gölgesi.
    softShadow(img, 726, 521, 92, 11, 0.3);
    for (int y = 458; y < 520; ++y)
        for (int x = 650; x < 770; ++x) put(img, x, y, (y - 458) % 7 == 0 ? Color{84, 52, 34} : Color{112, 72, 46});
    fillRect(img, 668, 476, 694, 500, Color{255, 198, 104});
    fillRect(img, 680, 476, 682, 500, Color{90, 60, 40});
    fillRect(img, 668, 487, 694, 489, Color{90, 60, 40});
    fillRect(img, 722, 482, 746, 520, Color{84, 54, 34});
    fillRect(img, 742, 412, 756, 444, Color{124, 64, 52});
    fillRect(img, 740, 408, 758, 414, Color{240, 244, 250});
    fillPolygon(img, {{640, 458}, {710, 404}, {780, 458}, {770, 466}, {710, 420}, {650, 466}}, Color{70, 46, 32});
    fillPolygon(img, {{636, 456}, {710, 400}, {784, 456}, {774, 460}, {710, 414}, {646, 460}}, Color{240, 244, 250});
    for (int y = 300; y < 410; ++y) // duman: yükseldikçe genişleyen, sağa kayan yumuşak sütun
        for (int x = 700; x < 830; ++x) {
            const double rise = 410.0 - y;
            const double column = std::exp(-std::pow((x - 749.0 - rise * 0.35) / (8.0 + rise * 0.22), 2.0));
            blend(img, x, y, Color{206, 210, 218},
                  0.5 * column * smoothstep(300.0, 380.0, y) * (0.6 + 0.6 * fbm(x / 14.0, y / 14.0, 923)));
        }
    for (int i = 0; i < 1700; ++i) { // yağan kar: çoğu küçük, öndekiler iri ve yumuşak
        const double fx = w * hash2(i, 1, 925);
        const double fy = h * hash2(i, 2, 925);
        const double r = 0.6 + 2.6 * std::pow(hash2(i, 3, 925), 3.0);
        const double op = 0.55 + 0.4 * hash2(i, 4, 925);
        for (int y = static_cast<int>(fy - r - 2); y <= static_cast<int>(fy + r + 2); ++y)
            for (int x = static_cast<int>(fx - r - 2); x <= static_cast<int>(fx + r + 2); ++x)
                blend(img, x, y, Color{250, 252, 255}, op * smoothstep(r + 1.0, r - 0.6, std::hypot(x - fx, y - fy)));
    }
    return ops::addNoise(ops::gaussianBlur(img, 0.45), ops::NoiseType::Gaussian, 2.0, 927);
}

// 3840 × 2160 gün batımı: bulut çizgileri, batan güneş, parıldayan deniz, yelkenli, kuşlar. Büyük görüntü:
// hız ölçümü, arayüzün akıcılığı ve küçültme için.
Image sunset4k() {
    const int w = 3840;
    const int h = 2160;
    const double horizon = 0.6 * h;
    const double sunX = 0.56 * w;
    const double sunY = horizon - 0.035 * h;
    const double sunR = 0.045 * h;
    Image img(w, h, 3);
    paint(img, [&](int x, int y) {
        const double dSun = std::hypot(x - sunX, y - sunY);
        if (y < horizon) {
            const double t = y / horizon;
            Color c = mix(Color{26, 34, 90}, Color{118, 60, 126}, smoothstep(0.0, 0.5, t));
            c = mix(c, Color{232, 108, 88}, smoothstep(0.4, 0.8, t));
            c = mix(c, Color{255, 184, 102}, smoothstep(0.78, 1.0, t));
            c = mix(c, Color{255, 200, 120}, 0.55 * std::exp(-dSun / (0.16 * h)));
            const double cloud = smoothstep(0.56, 0.74, fbm(x / 900.0, y / 70.0, 941)) * smoothstep(0.92, 0.35, t);
            c = mix(c, mix(Color{84, 48, 92}, Color{255, 150, 112}, smoothstep(0.3, 0.85, t)), 0.85 * cloud);
            c = mix(c, Color{255, 240, 190}, clamp01(sunR + 0.5 - dSun));
            const double u = static_cast<double>(x) / w; // solda uzak kara parçası
            const double land = horizon - h * 0.075 * smoothstep(0.42, 0.0, u) * (0.65 + 0.35 * fbm(u * 9.0, 0.4, 943));
            if (y > land) c = mix(Color{44, 26, 58}, Color{70, 40, 70}, 0.4 * fbm(x / 120.0, y / 120.0, 945, 2));
            return c;
        }
        const double depth = (y - horizon) / (h - horizon); // 0 ufuk, 1 ön
        Color c = mix(Color{132, 64, 92}, Color{14, 18, 46}, smoothstep(0.0, 0.8, depth));
        const double waves = fbm(x / (8.0 + 120.0 * depth), y / (1.2 + 26.0 * depth), 947);
        c = scale(c, 0.85 + 0.3 * waves);
        const double spread = 0.015 * w + 0.13 * w * depth; // güneşin denizdeki yolu öne doğru genişler
        const double path = std::exp(-0.5 * std::pow((x - sunX) / spread, 2.0)) * (1.0 - 0.6 * depth);
        const double glitter = smoothstep(0.58, 0.72, waves) * path;
        return mix(c, Color{255, 196, 128}, std::min(1.0, 0.25 * path + 1.1 * glitter));
    });
    const Color ink{34, 22, 44};
    const double bx = 0.74 * w;
    const double line = horizon + 30.0;
    const auto sailboat = [&](double flip, double opacity) { // flip = −1: yansıma
        const auto p = [&](double dx, double dy) { return Point{bx + dx, line + flip * dy}; };
        fillPolygon(img, {p(-74, -16), p(84, -16), p(62, 2), p(-56, 2)}, ink, opacity);
        fillPolygon(img, {p(6, -210), p(6, -26), p(104, -26)}, ink, opacity);
        fillPolygon(img, {p(-6, -188), p(-6, -26), p(-78, -26)}, ink, opacity);
        segment(img, bx, line - flip * 16.0, bx, line - flip * 218.0, 4.0, ink, opacity);
    };
    sailboat(-1.0, 0.3);
    sailboat(1.0, 1.0);
    for (int i = 0; i < 7; ++i) { // kuşlar
        const double qx = 0.26 * w + 0.12 * w * hash2(i, 1, 949);
        const double qy = 0.16 * h + 0.12 * h * hash2(i, 2, 949);
        const double s = 16.0 + 16.0 * hash2(i, 3, 949);
        segment(img, qx - s, qy - 0.4 * s, qx, qy, 4.0, Color{48, 30, 58});
        segment(img, qx, qy, qx + s, qy - 0.4 * s, 4.0, Color{48, 30, 58});
    }
    return img;
}

// 6 × 4 renk kartı (PPM): ten, gökyüzü, yaprak, ana ve ara renkler, altı gri basamak.
Image colorChart() {
    Image img(360, 240, 3, 24);
    const std::array<Color, 24> patches{{
        {120, 86, 70},   {200, 156, 132}, {96, 126, 166},  {84, 112, 64},   {140, 120, 190}, {96, 186, 168},
        {226, 124, 40},  {72, 92, 170},   {196, 84, 96},   {94, 60, 110},   {160, 190, 64},  {230, 164, 44},
        {40, 60, 150},   {70, 150, 70},   {176, 48, 56},   {236, 200, 40},  {190, 84, 150},  {20, 136, 166},
        {243, 243, 242}, {200, 200, 200}, {160, 160, 160}, {122, 122, 121}, {84, 84, 85},    {52, 52, 52},
    }};
    for (std::size_t i = 0; i < patches.size(); ++i) {
        const int x = 9 + static_cast<int>(i % 6) * 58;
        const int y = 7 + static_cast<int>(i / 6) * 58;
        fillRect(img, x, y, x + 52, y + 52, patches[i]);
    }
    return img;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Kullanım: imagelab_samples <klasör>\n";
        return 2;
    }
    try {
        const fs::path dir = imglib::pathFromUtf8(argv[1]);
        fs::create_directories(dir);
        int count = 0;
        // JPEG kalitesi yalnızca .jpg dosyalarında kullanılır.
        const auto save = [&](std::string_view name, const Image& image, int quality = 92) {
            imglib::save(image, dir / imglib::pathFromUtf8(name), quality);
            std::cout << name << "  " << image.width() << " x " << image.height() << ", " << image.channels()
                      << " kanal\n";
            ++count;
        };
        save("paralar.jpg", coins());
        save("belge.jpg", document());
        const Image scene = landscape();
        save("manzara.png", scene);
        save("gurultulu.png", ops::addNoise(scene, ops::NoiseType::SaltPepper, 6.0, 77)); // kayıpsız kalmalı
        save("yol.jpg", road());
        save("hucreler.png", cells());
        save("gece_sehir.jpg", nightCity(), 90);
        save("sisli_gol.jpg", foggyLake());
        save("renk_cemberi.png", colorWheel());
        save("test_deseni.png", testChart());
        save("bulanik_tabela.png", blurrySign());
        const Image still = fruits();
        save("meyveler.jpg", still);
        save("karanlik.jpg", underexposed(still));
        save("piksel_ikon.png", pixelIcon());
        save("seffaf_etiket.png", sticker());
        save("ay_yuzeyi.pgm", moon());
        save("geometrik.bmp", shapes());
        save("kış_manzarası.jpg", winter(), 90);
        save("gunbatimi_4k.jpg", sunset4k(), 88);
        save("renk_karti.ppm", colorChart());
        std::cout << count << " görüntü yazıldı: " << imglib::toUtf8(dir) << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "hata: " << e.what() << '\n';
        return 1;
    }
}
