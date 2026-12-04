// Yerleşik filtreler: ops:: işlevlerini arayüze ve komut satırına açan tanımlar.
// Yeni filtre eklemek = buraya bir define(...) eklemek. Arayüz koduna dokunmak gerekmez.
#include <imglib/FilterRegistry.hpp>
#include <imglib/Kernel.hpp>
#include <imglib/ops/effects.hpp>
#include <imglib/ops/geometry.hpp>
#include <imglib/ops/histogram.hpp>
#include <imglib/ops/hough.hpp>
#include <imglib/ops/neighborhood.hpp>
#include <imglib/ops/point.hpp>
#include <imglib/ops/segmentation.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace imglib {
namespace {

constexpr const char* kPresets = "Hazır zincirler";
constexpr const char* kColor = "Renk";
constexpr const char* kGeometry = "Geometri";
constexpr const char* kBlur = "Bulanıklaştırma";
constexpr const char* kSharpen = "Keskinleştirme";
constexpr const char* kEdges = "Kenar bulma";
constexpr const char* kHistogram = "Histogram";
constexpr const char* kConvolution = "Konvolüsyon";
constexpr const char* kSegmentation = "Bölütleme";
constexpr const char* kEffects = "Efekt";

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

std::string sizeText(const Image& img) {
    return std::to_string(img.width()) + " × " + std::to_string(img.height()) + " piksel";
}

ParamSpec sigmaParam(double def) {
    return ParamSpec::real("sigma", "Yumuşatma (σ, 0 = yok)", 0.0, 5.0, def, 0.1);
}

// Gri kopya; σ > 0 ise Gauss ile yumuşatılmış (eşiklemeden önce gürültüyü bastırır).
Image smoothGray(const Image& src, double sigma) {
    Image gray = ops::grayscale(src);
    return sigma > 0.0 ? ops::gaussianBlur(gray, sigma) : gray;
}

ParamSpec polarityParam() {
    return ParamSpec::choice("polarity", "Nesneler",
                             {"Otomatik (az olan sınıf)", "Açık renkli (koyu zemin)", "Koyu renkli (açık zemin)"}, 0);
}

ParamSpec connectivityParam() {
    return ParamSpec::choice("connectivity", "Komşuluk", {"8 komşu (köşegenler dahil)", "4 komşu"}, 0);
}

ops::Connectivity connectivityOf(const Params& p) {
    return paramInt(p, "connectivity") == 1 ? ops::Connectivity::Four : ops::Connectivity::Eight;
}

// Otsu ile ikili maske: nesneler beyaz (255), zemin siyah. polarity 0: piksellerin azı nesne sayılır
// (zemin genellikle görüntünün çoğunu kaplar), 1: açık tonlar nesne, 2: koyu tonlar nesne.
struct Mask {
    Image image;
    int level = 0;
    bool brightObjects = true;
};

Mask otsuMask(const Image& gray, int polarity) {
    const Histogram hist = ops::histogram(gray, 0);
    const int level = ops::otsuLevel(hist);
    std::uint64_t bright = 0;
    for (int v = level; v < 256; ++v) bright += hist[static_cast<std::size_t>(v)];
    const bool brightObjects = polarity == 1 || (polarity == 0 && 2 * bright <= gray.pixelCount());
    Image mask = ops::threshold(gray, level);
    if (!brightObjects) mask = ops::invert(mask);
    return {std::move(mask), level, brightObjects};
}

std::string countText(int count, const char* noun) {
    return count == 0 ? std::string(noun) + " bulunamadı" : std::to_string(count) + " " + noun + " bulundu";
}

void addPresetFilters(FilterRegistry& r) {
    define(r,
           {"document_scan", "Belge tarama", kPresets,
            "Hazır zincir: gri → Gauss → eşik. Gölgeli sayfa fotoğrafını temiz siyah-beyaz taramaya çevirir. "
            "Uyarlamalı yöntem her pikseli çevresinin ortalamasıyla karşılaştırır, gölge sorun olmaz; Otsu bütün "
            "sayfaya tek eşik uygular.",
            {ParamSpec::choice("method", "Yöntem", {"Uyarlamalı (gölgeye dayanıklı)", "Otsu (tek eşik)"}, 0),
             sigmaParam(1.0), ParamSpec::integer("radius", "Pencere yarıçapı", 3, 100, 25),
             ParamSpec::integer("offset", "Hassasiyet (ofset)", 0, 60, 12)}},
           [](const Image& src, const Params& p) {
               const Image gray = smoothGray(src, paramReal(p, "sigma"));
               if (paramInt(p, "method") == 1) {
                   const int level = ops::otsuLevel(ops::histogram(gray, 0));
                   return result(ops::threshold(gray, level), "Otsu eşiği: " + std::to_string(level));
               }
               const int radius = paramInt(p, "radius");
               return result(ops::adaptiveThreshold(gray, radius, paramInt(p, "offset")),
                             "uyarlamalı eşik, " + windowText(radius));
           });

    define(r,
           {"count_objects", "Nesne sayma", kPresets,
            "Hazır zincir: gri → Gauss → Otsu eşiği → açma (gürültü ve ince köprüler silinir) → bağlı bileşen "
            "etiketleme. Her nesne ayrı renkte ve numaralı; kaç nesne bulunduğu durum çubuğunda yazar.",
            {sigmaParam(2.0), polarityParam(), ParamSpec::integer("clean", "Temizleme (açma yarıçapı)", 0, 10, 2),
             ParamSpec::integer("min_area", "En küçük alan (piksel)", 1, 100000, 30),
             ParamSpec::choice("output", "Çıktı", {"Renkli etiketler", "Görüntü üzerinde"}, 1)}}, // components ile aynı sıra
           [](const Image& src, const Params& p) {
               const Mask mask = otsuMask(smoothGray(src, paramReal(p, "sigma")), paramInt(p, "polarity"));
               const int clean = paramInt(p, "clean");
               const Image binary =
                   clean > 0 ? ops::morphology(mask.image, ops::MorphOp::Open, clean, ops::MorphShape::Disk) : mask.image;
               const ops::Labeling labels = ops::labelComponents(binary, ops::Connectivity::Eight, paramInt(p, "min_area"));
               Image out = paramInt(p, "output") == 0 ? ops::colorizeLabels(labels) : ops::overlayLabels(src, labels);
               return result(std::move(out), countText(labels.count(), "nesne") + " · Otsu eşiği " +
                                                 std::to_string(mask.level) +
                                                 (mask.brightObjects ? " · açık nesneler" : " · koyu nesneler"));
           });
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
           {"hsv", "Ton / doygunluk (HSV)", kColor,
            "Pikseli HSV'ye çevirir: tonu renk çemberinde döndürür, doygunluğu ve parlaklığı ölçekler, sonra RGB'ye "
            "döner. Gri görüntüde yalnızca parlaklık değişir.",
            {ParamSpec::real("hue", "Ton kaydırma (°)", -180.0, 180.0, 0.0, 1.0),
             ParamSpec::real("saturation", "Doygunluk (×)", 0.0, 3.0, 1.4, 0.05),
             ParamSpec::real("value", "Parlaklık (×)", 0.0, 3.0, 1.0, 0.05)}},
           [](const Image& src, const Params& p) {
               return result(ops::adjustHsv(src, paramReal(p, "hue"), paramReal(p, "saturation"), paramReal(p, "value")));
           });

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
           {"rotate_free", "Döndür (serbest açı)", kGeometry,
            "İstenen açıyla döndürür (ters eşleme: her hedef pikselin kaynaktaki yeri bulunup örneklenir). Tuval "
            "genişletilirse köşeler kırpılmaz.",
            {ParamSpec::real("angle", "Açı (°, + saat yönü)", -180.0, 180.0, 15.0, 0.5),
             ParamSpec::boolean("expand", "Tuvali genişlet", true),
             ParamSpec::choice("background", "Boş alan", {"Siyah", "Beyaz"}, 0), interpParam()}},
           [](const Image& src, const Params& p) {
               const std::uint8_t background = paramInt(p, "background") == 1 ? 255 : 0;
               Image out = ops::rotate(src, paramReal(p, "angle"), paramBool(p, "expand"), interpOf(p), background);
               std::string message = sizeText(out);
               return result(std::move(out), std::move(message));
           });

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

    define(r,
           {"bilateral", "Bilateral (kenar koruyan)", kBlur,
            "Komşunun ağırlığı hem uzaklığına hem renk farkına bağlı: kenarın öbür yakası (rengi çok farklı) "
            "neredeyse hiç sayılmaz. Düz bölgeler yumuşar, kenarlar keskin kalır. Yavaştır: pencere (2r+1)².",
            {ParamSpec::real("sigma_space", "Uzay σ", 0.5, 8.0, 3.0, 0.1),
             ParamSpec::real("sigma_color", "Renk σ", 1.0, 150.0, 30.0, 1.0)}},
           [](const Image& src, const Params& p) {
               const double sigmaSpace = paramReal(p, "sigma_space");
               const int radius = std::max(1, static_cast<int>(std::ceil(2.0 * sigmaSpace)));
               return result(ops::bilateral(src, sigmaSpace, paramReal(p, "sigma_color")), windowText(radius));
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
           {"canny", "Canny", kEdges,
            "Gauss → Sobel → en büyük olmayanı bastırma → çift eşik + histerezis. Bir piksel kalınlığında, kopuksuz "
            "kenar çizgileri verir. Üst eşiği aşan kesin kenardır; alt eşiği aşan ancak kesin kenara bağlıysa kalır.",
            {sigmaParam(1.4), ParamSpec::integer("low", "Alt eşik", 1, 1000, 40),
             ParamSpec::integer("high", "Üst eşik", 1, 1000, 100)}},
           [](const Image& src, const Params& p) {
               const int low = paramInt(p, "low");
               const int high = paramInt(p, "high");
               Image out = ops::canny(src, paramReal(p, "sigma"), low, high);
               const auto count = std::count(out.begin(), out.end(), std::uint8_t{255});
               std::string message = std::to_string(count) + " kenar pikseli";
               if (low > high) message += " (alt ve üst eşik yer değiştirdi)";
               return result(std::move(out), std::move(message));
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

    define(r,
           {"hough", "Hough doğruları", kEdges,
            "Canny kenarlarındaki düz çizgileri bulur ve kırmızıyla çizer: her kenar pikseli içinden geçebilecek "
            "doğrulara oy verir, çok oy alan (ρ, θ) doğrultuları seçilir. Şerit, bina ve belge kenarı bulmada kullanılır.",
            {ParamSpec::integer("lines", "En çok doğru", 1, 50, 10),
             ParamSpec::integer("votes", "Oy eşiği (kısa kenarın %'si)", 5, 100, 30),
             ParamSpec::integer("edge", "Kenar eşiği (Canny üst)", 10, 1000, 100)}},
           [](const Image& src, const Params& p) {
               const int edge = paramInt(p, "edge");
               const Image edges = ops::canny(src, 1.4, edge * 0.4, edge);
               const int shortSide = std::min(src.width(), src.height());
               const int minVotes = std::max(5, shortSide * paramInt(p, "votes") / 100);
               const std::vector<ops::HoughLine> lines = ops::houghLines(edges, paramInt(p, "lines"), minVotes);
               return result(ops::drawLines(src, lines, {255, 48, 48}, std::max(2, shortSide / 300)),
                             countText(static_cast<int>(lines.size()), "doğru"));
           });
}

void addHistogramFilters(FilterRegistry& r) {
    define(r,
           {"equalize", "Histogram eşitleme", kHistogram,
            "Birikimli dağılımla (CDF) tonları bütün aralığa yayar; düşük kontrastlı görüntüyü açar.",
            {ParamSpec::choice("mode", "Renkli görüntüde", {"Parlaklığa göre (renk tonu korunur)", "Her kanal ayrı"}, 0)}},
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

void addSegmentationFilters(FilterRegistry& r) {
    define(r,
           {"otsu", "Otsu eşikleme", kSegmentation,
            "Eşiği histogramdan kendisi bulur: pikselleri iki sınıfa ayırıp sınıflar arası varyansı en büyük yapan "
            "ton seçilir. Bulunan eşik durum çubuğunda yazar.",
            {sigmaParam(0.0), ParamSpec::boolean("invert", "Tersine çevir", false)}},
           [](const Image& src, const Params& p) {
               const Image gray = smoothGray(src, paramReal(p, "sigma"));
               const int level = ops::otsuLevel(ops::histogram(gray, 0));
               Image out = ops::threshold(gray, level);
               if (paramBool(p, "invert")) out = ops::invert(out);
               return result(std::move(out), "Otsu eşiği: " + std::to_string(level));
           });

    define(r,
           {"adaptive_threshold", "Uyarlamalı eşikleme", kSegmentation,
            "Her piksel çevresindeki pencerenin ortalamasıyla karşılaştırılır: ortalamadan ofset kadar koyusu siyah, "
            "gerisi beyaz. Işığı düzgün olmayan görüntülerde tek eşikten iyi sonuç verir.",
            {ParamSpec::integer("radius", "Pencere yarıçapı", 1, 100, 15),
             ParamSpec::integer("offset", "Ofset", 0, 60, 10)}},
           [](const Image& src, const Params& p) {
               const int radius = paramInt(p, "radius");
               return result(ops::adaptiveThreshold(src, radius, paramInt(p, "offset")), windowText(radius));
           });

    define(r,
           {"morphology", "Morfoloji", kSegmentation,
            "Penceredeki en küçük (aşındırma) ya da en büyük (genişletme) değer. Açma küçük parlak lekeleri ve ince "
            "köprüleri, kapama küçük koyu delikleri siler. Eşik sonrası ikili görüntüde de renklide de çalışır.",
            {ParamSpec::choice("op", "İşlem", {"Aşındırma", "Genişletme", "Açma", "Kapama"}, 2),
             ParamSpec::integer("radius", "Yarıçap (r)", 1, 20, 2),
             ParamSpec::choice("shape", "Pencere", {"Kare", "Disk"}, 1)}},
           [](const Image& src, const Params& p) {
               static constexpr std::array<ops::MorphOp, 4> kOps{ops::MorphOp::Erode, ops::MorphOp::Dilate,
                                                                  ops::MorphOp::Open, ops::MorphOp::Close};
               const int radius = paramInt(p, "radius");
               const auto shape = paramInt(p, "shape") == 0 ? ops::MorphShape::Square : ops::MorphShape::Disk;
               return result(ops::morphology(src, kOps[static_cast<std::size_t>(paramInt(p, "op"))], radius, shape),
                             windowText(radius));
           });

    define(r,
           {"components", "Bağlı bileşenler", kSegmentation,
            "Birbirine değen ön plan piksellerini tek nesne sayar (iki geçişli birleşim-bul). Girdi önce Otsu "
            "eşiğiyle ikiliye çevrilir. Her bileşen ayrı renkte; sayısı durum çubuğunda.",
            {polarityParam(), connectivityParam(), ParamSpec::integer("min_area", "En küçük alan (piksel)", 1, 100000, 1),
             ParamSpec::choice("output", "Çıktı", {"Renkli etiketler", "Görüntü üzerinde"}, 0)}},
           [](const Image& src, const Params& p) {
               const Mask mask = otsuMask(ops::grayscale(src), paramInt(p, "polarity"));
               const ops::Labeling labels = ops::labelComponents(mask.image, connectivityOf(p), paramInt(p, "min_area"));
               Image out = paramInt(p, "output") == 0 ? ops::colorizeLabels(labels) : ops::overlayLabels(src, labels);
               return result(std::move(out), countText(labels.count(), "bileşen"));
           });
}

void addEffectFilters(FilterRegistry& r) {
    define(r,
           {"noise", "Gürültü ekle", kEffects,
            "Tuz-biber: piksellerin verilen yüzdesi rastgele siyah ya da beyaz olur (medyan temizler). Gauss: her "
            "kanala σ standart sapmalı gürültü eklenir (Gauss bulanıklığı azaltır). Aynı tohum aynı gürültüyü verir.",
            {ParamSpec::choice("type", "Tür", {"Tuz-biber", "Gauss"}, 0),
             ParamSpec::real("amount", "Miktar (tuz-biber: %, Gauss: σ)", 0.0, 100.0, 5.0, 0.5),
             ParamSpec::integer("seed", "Tohum", 0, 99999, 1)}},
           [](const Image& src, const Params& p) {
               const auto type = paramInt(p, "type") == 0 ? ops::NoiseType::SaltPepper : ops::NoiseType::Gaussian;
               return result(ops::addNoise(src, type, paramReal(p, "amount"), static_cast<std::uint32_t>(paramInt(p, "seed"))));
           });

    define(r,
           {"dither", "Floyd–Steinberg", kEffects,
            "Tonları azaltır, yuvarlama hatasını komşu piksellere dağıtır: az sayıda tonla bile ara tonlar nokta "
            "yoğunluğuyla görünür (gazete baskısı, eski ekranlar).",
            {ParamSpec::choice("palette", "Palet", {"Siyah-beyaz (gri)", "Renkli"}, 0),
             ParamSpec::integer("levels", "Kanal başına ton", 2, 16, 2)}},
           [](const Image& src, const Params& p) {
               return result(ops::ditherFloydSteinberg(src, paramInt(p, "levels"), paramInt(p, "palette") == 1));
           });

    define(r,
           {"pixelate", "Piksel mozaik", kEffects,
            "Görüntüyü karelere böler, her kare kendi ortalama rengine boyanır (yüz / plaka gizleme).",
            {ParamSpec::integer("block", "Kare boyu (piksel)", 2, 128, 12)}},
           [](const Image& src, const Params& p) { return result(ops::pixelate(src, paramInt(p, "block"))); });

    define(r,
           {"vignette", "Vinyet", kEffects, "Kenarlara doğru yumuşakça karartır; bakışı merkeze toplar.",
            {ParamSpec::real("strength", "Güç", 0.0, 1.0, 0.6, 0.05),
             ParamSpec::real("start", "Başlangıç (merkezden)", 0.0, 0.95, 0.35, 0.05)}},
           [](const Image& src, const Params& p) {
               return result(ops::vignette(src, paramReal(p, "strength"), paramReal(p, "start")));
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
    // Kategoriler ilk kayıt sırasıyla listelenir: hazır zincirler en üstte (karşılama ekranından sonra ilk
    // görünen), en genel araç (özel çekirdek) en altta.
    addPresetFilters(registry);
    addColorFilters(registry);
    addGeometryFilters(registry);
    addBlurFilters(registry);
    addSharpenFilters(registry);
    addEdgeFilters(registry);
    addHistogramFilters(registry);
    addSegmentationFilters(registry);
    addEffectFilters(registry);
    addConvolutionFilters(registry);
}

void registerBuiltinFilters() {
    static std::once_flag once;
    std::call_once(once, [] { addBuiltinFilters(FilterRegistry::instance()); });
}

} // namespace imglib
