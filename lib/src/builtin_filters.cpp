// Yerleşik filtreler: ops:: işlevlerini arayüze ve komut satırına açan tanımlar.
// Yeni filtre eklemek = buraya bir define(...) eklemek. Arayüz koduna dokunmak gerekmez.
#include <imglib/FilterRegistry.hpp>
#include <imglib/Kernel.hpp>
#include <imglib/ops/geometry.hpp>
#include <imglib/ops/histogram.hpp>
#include <imglib/ops/neighborhood.hpp>
#include <imglib/ops/point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace imglib {
namespace {

constexpr const char* kColor = "Renk";
constexpr const char* kGeometry = "Geometri";
constexpr const char* kBlur = "Bulanıklaştırma";
constexpr const char* kSharpen = "Keskinleştirme";
constexpr const char* kEdges = "Kenar bulma";
constexpr const char* kHistogram = "Histogram";
constexpr const char* kConvolution = "Konvolüsyon";

FilterOutput result(Image image, std::string message = {}) {
    return FilterOutput{std::move(image), std::move(message)};
}

// Tanım + lambda → kayıt defterine fabrika olarak ekle.
void define(FilterRegistry& registry, FilterInfo info, FunctionFilter::Function fn) {
    registry.add([info = std::move(info), fn = std::move(fn)] { return std::make_unique<FunctionFilter>(info, fn); });
}

ParamSpec interpParam() {
    return ParamSpec::choice("interp", "Ara değerleme", {"En yakın komşu", "Bilineer"}, 1);
}

ops::Interp interpOf(const Params& p) {
    return paramInt(p, "interp") == 0 ? ops::Interp::Nearest : ops::Interp::Bilinear;
}

int scaled(int length, double factor) {
    return std::max(1, static_cast<int>(std::lround(length * factor)));
}

ParamSpec borderParam() {
    return ParamSpec::choice("border", "Kenar", {"Uzat (en yakın piksel)", "Yansıt", "Sıfır (siyah)"}, 0);
}

BorderMode borderOf(const Params& p) {
    switch (paramInt(p, "border")) {
    case 1: return BorderMode::Reflect;
    case 2: return BorderMode::Zero;
    default: return BorderMode::Clamp;
    }
}

ParamSpec edgeScaleParam() {
    return ParamSpec::choice("scale", "Ölçekleme", {"Kırp (0–255)", "En güçlü kenar = 255"}, 1);
}

std::string windowText(int radius) {
    const std::string side = std::to_string(2 * radius + 1);
    return "pencere " + side + " × " + side;
}

void addColorFilters(FilterRegistry& r) {
    define(r, {"grayscale", "Gri tonlama", kColor, "Renkleri parlaklık değerine çevirir: 0.299 R + 0.587 G + 0.114 B.", {}},
           [](const Image& src, const Params&) { return result(ops::grayscale(src)); });

    define(r, {"invert", "Negatif", kColor, "Her kanalı tersine çevirir: 255 − p.", {}},
           [](const Image& src, const Params&) { return result(ops::invert(src)); });

    define(r,
           {"brightness_contrast", "Parlaklık / Kontrast", kColor,
            "Kontrastı orta gri etrafında ölçekler, sonra parlaklığı ekler.",
            {ParamSpec::integer("brightness", "Parlaklık", -255, 255, 20),
             ParamSpec::real("contrast", "Kontrast", 0.0, 4.0, 1.2, 0.05)}},
           [](const Image& src, const Params& p) {
               return result(ops::brightnessContrast(src, paramReal(p, "brightness"), paramReal(p, "contrast")));
           });

    define(r,
           {"gamma", "Gamma düzeltme", kColor, "Orta tonları aydınlatır (γ > 1) ya da koyulaştırır (γ < 1).",
            {ParamSpec::real("gamma", "Gamma (γ)", 0.1, 5.0, 1.6, 0.05)}},
           [](const Image& src, const Params& p) { return result(ops::gammaCorrection(src, paramReal(p, "gamma"))); });

    define(r,
           {"threshold", "Eşikleme", kColor, "Gri değeri eşiğe eşit ya da büyük olan pikseller beyaz, diğerleri siyah olur.",
            {ParamSpec::integer("level", "Eşik", 0, 255, 128)}},
           [](const Image& src, const Params& p) { return result(ops::threshold(src, paramInt(p, "level"))); });

    define(r,
           {"sepia", "Sepya", kColor, "Eski fotoğraf tonu verir.",
            {ParamSpec::real("amount", "Yoğunluk", 0.0, 1.0, 1.0, 0.05)}},
           [](const Image& src, const Params& p) { return result(ops::sepia(src, paramReal(p, "amount"))); });

    define(r,
           {"posterize", "Posterleştirme", kColor, "Her kanaldaki ton sayısını azaltır.",
            {ParamSpec::integer("levels", "Seviye sayısı", 2, 64, 4)}},
           [](const Image& src, const Params& p) { return result(ops::posterize(src, paramInt(p, "levels"))); });
}

void addGeometryFilters(FilterRegistry& r) {
    define(r,
           {"flip", "Çevir", kGeometry, "Görüntüyü yatay (ayna) ya da dikey eksende çevirir.",
            {ParamSpec::choice("direction", "Yön", {"Yatay (ayna)", "Dikey"}, 0)}},
           [](const Image& src, const Params& p) {
               return result(paramInt(p, "direction") == 0 ? ops::flipHorizontal(src) : ops::flipVertical(src));
           });

    define(r,
           {"rotate", "Döndür (90°)", kGeometry, "Görüntüyü 90° adımlarla döndürür.",
            {ParamSpec::choice("angle", "Açı", {"90° saat yönünde", "180°", "90° saat yönünün tersine"}, 0)}},
           [](const Image& src, const Params& p) { return result(ops::rotate90(src, paramInt(p, "angle") + 1)); });

    define(r,
           {"crop", "Kırp", kGeometry, "Her kenardan yüzde olarak kırpar.",
            {ParamSpec::integer("left", "Sol (%)", 0, 45, 10), ParamSpec::integer("top", "Üst (%)", 0, 45, 10),
             ParamSpec::integer("right", "Sağ (%)", 0, 45, 10), ParamSpec::integer("bottom", "Alt (%)", 0, 45, 10)}},
           [](const Image& src, const Params& p) {
               const int w = src.width();
               const int h = src.height();
               const int x0 = w * paramInt(p, "left") / 100;
               const int y0 = h * paramInt(p, "top") / 100;
               const int x1 = w - w * paramInt(p, "right") / 100;
               const int y1 = h - h * paramInt(p, "bottom") / 100;
               return result(ops::crop(src, x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0)));
           });

    define(r,
           {"scale", "Ölçekle (%)", kGeometry, "Görüntüyü yüzdeyle büyütür ya da küçültür.",
            {ParamSpec::real("percent", "Ölçek (%)", 1.0, 400.0, 50.0, 1.0), interpParam()}},
           [](const Image& src, const Params& p) {
               const double f = paramReal(p, "percent") / 100.0;
               return result(ops::resize(src, scaled(src.width(), f), scaled(src.height(), f), interpOf(p)));
           });

    define(r,
           {"resize", "Yeniden boyutlandır", kGeometry,
            "Piksel cinsinden yeni boyut. 0 verilen kenar, en-boy oranı korunarak hesaplanır.",
            {ParamSpec::integer("width", "Genişlik", 0, kMaxDimension, 640),
             ParamSpec::integer("height", "Yükseklik", 0, kMaxDimension, 0), interpParam()}},
           [](const Image& src, const Params& p) {
               int w = paramInt(p, "width");
               int h = paramInt(p, "height");
               if (w == 0 && h == 0) return result(src, "boyut değişmedi");
               if (w == 0) w = scaled(src.width(), static_cast<double>(h) / src.height());
               if (h == 0) h = scaled(src.height(), static_cast<double>(w) / src.width());
               return result(ops::resize(src, w, h, interpOf(p)), std::to_string(w) + " × " + std::to_string(h) + " piksel");
           });
}

void addBlurFilters(FilterRegistry& r) {
    define(r,
           {"box_blur", "Kutu bulanıklığı", kBlur,
            "Her piksel, (2r+1)×(2r+1) komşuluğun ortalaması olur. Kayan toplamla hesaplanır: süre yarıçaptan bağımsız.",
            {ParamSpec::integer("radius", "Yarıçap (r)", 1, 50, 2), borderParam()}},
           [](const Image& src, const Params& p) {
               const int radius = paramInt(p, "radius");
               return result(ops::boxBlur(src, radius, borderOf(p)), windowText(radius));
           });

    define(r,
           {"gaussian", "Gauss bulanıklığı", kBlur,
            "Gauss ağırlıklı ortalama: yakın komşu daha çok sayılır. Ayrılabilir: önce yatay, sonra dikey 1B geçiş.",
            {ParamSpec::real("sigma", "Sigma (σ)", 0.3, 20.0, 2.0, 0.1), borderParam()}},
           [](const Image& src, const Params& p) {
               const double sigma = paramReal(p, "sigma");
               const std::string side = std::to_string(2 * gaussianRadius(sigma) + 1);
               return result(ops::gaussianBlur(src, sigma, borderOf(p)),
                             "çekirdek " + side + " × " + side + " (2 × " + side + " dokunuş)");
           });

    define(r,
           {"median", "Medyan", kBlur,
            "Komşuluktaki değerlerin ortancası: tuz-biber gürültüsünü kenarları bozmadan siler. Kayan histogramla "
            "(Huang) hesaplanır.",
            {ParamSpec::integer("radius", "Yarıçap (r)", 1, 15, 1), borderParam()}},
           [](const Image& src, const Params& p) {
               const int radius = paramInt(p, "radius");
               return result(ops::median(src, radius, borderOf(p)), windowText(radius));
           });
}

void addSharpenFilters(FilterRegistry& r) {
    define(r,
           {"sharpen", "Keskinleştir", kSharpen,
            "3×3 çekirdek: merkez 1 + 4a, dört komşu −a. Kenarlardaki geçişi sertleştirir; a = 0 görüntüyü değiştirmez.",
            {ParamSpec::real("amount", "Miktar (a)", 0.0, 5.0, 1.0, 0.1)}},
           [](const Image& src, const Params& p) { return result(ops::sharpen(src, paramReal(p, "amount"))); });

    define(r,
           {"unsharp", "Keskinlik maskesi", kSharpen,
            "Görüntüden bulanık kopyası çıkarılır; kalan ayrıntı miktarla çarpılıp geri eklenir. Eşikten küçük "
            "farklar (düz bölgedeki gürültü) güçlendirilmez.",
            {ParamSpec::real("sigma", "Yarıçap (σ)", 0.3, 10.0, 1.5, 0.1),
             ParamSpec::real("amount", "Miktar", 0.0, 5.0, 1.0, 0.1), ParamSpec::integer("threshold", "Eşik", 0, 64, 0)}},
           [](const Image& src, const Params& p) {
               return result(ops::unsharpMask(src, paramReal(p, "sigma"), paramReal(p, "amount"), paramInt(p, "threshold")));
           });
}

void addEdgeFilters(FilterRegistry& r) {
    define(r,
           {"sobel", "Sobel", kEdges,
            "Gradyan büyüklüğü √(Gx² + Gy²). Gx ve Gy ayrılabilir 3×3 Sobel çekirdekleriyle bulunur; renkli görüntü "
            "önce griye çevrilir.",
            {edgeScaleParam()}},
           [](const Image& src, const Params& p) {
               return result(ops::edges(src, ops::EdgeOperator::Sobel, paramInt(p, "scale") == 1));
           });

    define(r,
           {"prewitt", "Prewitt", kEdges,
            "Sobel gibi gradyan büyüklüğü; türevin dik yönündeki komşuları eşit ağırlıkla (1 1 1) yumuşatır.",
            {edgeScaleParam()}},
           [](const Image& src, const Params& p) {
               return result(ops::edges(src, ops::EdgeOperator::Prewitt, paramInt(p, "scale") == 1));
           });

    define(r,
           {"laplacian", "Laplace", kEdges,
            "İkinci türevin büyüklüğü: tonun hızla değiştiği yerler parlar. Gürültüye duyarlıdır; önce Gauss "
            "bulanıklığı iyi gelir.",
            {ParamSpec::choice("neighbors", "Komşuluk", {"4 komşu", "8 komşu (köşegenler dahil)"}, 0), edgeScaleParam()}},
           [](const Image& src, const Params& p) {
               return result(ops::laplacian(src, paramInt(p, "neighbors") == 1, paramInt(p, "scale") == 1));
           });

    define(r,
           {"emboss", "Kabartma", kEdges,
            "Sol üstten sağ alta yönlü türev + orta gri: görüntü kabartma gibi görünür.",
            {ParamSpec::real("strength", "Güç", 0.1, 5.0, 1.0, 0.1)}},
           [](const Image& src, const Params& p) { return result(ops::emboss(src, paramReal(p, "strength"))); });
}

void addHistogramFilters(FilterRegistry& r) {
    define(r,
           {"equalize", "Histogram eşitleme", kHistogram,
            "Birikimli dağılımla (CDF) tonları bütün aralığa yayar; düşük kontrastlı görüntüyü açar.",
            {ParamSpec::choice("mode", "Renkli görüntüde", {"Parlaklığa göre (renkler korunur)", "Her kanal ayrı"}, 0)}},
           [](const Image& src, const Params& p) {
               const auto mode = paramInt(p, "mode") == 0 ? ops::ColorMode::Luma : ops::ColorMode::PerChannel;
               return result(ops::equalize(src, mode));
           });

    define(r,
           {"auto_contrast", "Otomatik kontrast", kHistogram,
            "En koyu tonu 0'a, en açığı 255'e doğrusal olarak gerer. Uçlardan verilen yüzde kadar piksel (aykırı "
            "değerler) yok sayılır.",
            {ParamSpec::real("clip", "Uçlardan kırp (%)", 0.0, 10.0, 0.5, 0.1)}},
           [](const Image& src, const Params& p) {
               const double clip = paramReal(p, "clip");
               const ops::ToneRange range = ops::toneRange(src, clip);
               return result(ops::autoContrast(src, clip), "aralık " + std::to_string(range.low) + "–" +
                                                               std::to_string(range.high) + " → 0–255");
           });
}

void addConvolutionFilters(FilterRegistry& r) {
    static constexpr std::array<const char*, 9> labels{"Sol üst", "Üst",     "Sağ üst", "Sol",    "Merkez",
                                                       "Sağ",     "Sol alt", "Alt",     "Sağ alt"};
    const auto key = [](int i) { return "k" + std::to_string(i / 3) + std::to_string(i % 3); }; // satır, sütun
    std::vector<ParamSpec> params;
    for (int i = 0; i < 9; ++i)
        params.push_back(ParamSpec::real(key(i), labels[static_cast<std::size_t>(i)], -10.0, 10.0, i == 4 ? 1.0 : 0.0, 0.5)
                             .inGrid("Ağırlıklar", i / 3, i % 3)); // arayüzde 3 × 3 kutu
    params.push_back(ParamSpec::real("divisor", "Bölen (0 = toplam)", 0.0, 100.0, 0.0, 0.5));
    params.push_back(ParamSpec::integer("offset", "Ofset", -255, 255, 0));
    params.push_back(ParamSpec::boolean("absolute", "Mutlak değer", false));
    params.push_back(borderParam());

    define(r,
           {"kernel3x3", "Özel 3×3 çekirdek", kConvolution,
            "Ağırlıkları kendin gir: sonuç = Σ ağırlık · piksel / bölen + ofset. Bölen 0 ise ağırlıkların toplamı "
            "(toplam 0 ise 1) kullanılır. Örnek: merkez 5, dört komşu −1 → keskinleştirme.",
            std::move(params)},
           [key](const Image& src, const Params& p) {
               std::vector<float> weights(9);
               double sum = 0.0;
               for (int i = 0; i < 9; ++i) {
                   weights[static_cast<std::size_t>(i)] = static_cast<float>(paramReal(p, key(i)));
                   sum += weights[static_cast<std::size_t>(i)];
               }
               double divisor = paramReal(p, "divisor");
               if (divisor == 0.0) divisor = std::abs(sum) > 1e-9 ? sum : 1.0;
               for (float& w : weights) w = static_cast<float>(w / divisor);
               return result(ops::convolve(src, Kernel(3, 3, std::move(weights)), borderOf(p), paramInt(p, "offset"),
                                           paramBool(p, "absolute")),
                             "bölen " + formatNumber(divisor));
           });
}

} // namespace

void addBuiltinFilters(FilterRegistry& registry) {
    addColorFilters(registry);
    addGeometryFilters(registry);
    addBlurFilters(registry);
    addSharpenFilters(registry);
    addEdgeFilters(registry);
    addHistogramFilters(registry);
    addConvolutionFilters(registry);
}

void registerBuiltinFilters() {
    static std::once_flag once;
    std::call_once(once, [] { addBuiltinFilters(FilterRegistry::instance()); });
}

} // namespace imglib
