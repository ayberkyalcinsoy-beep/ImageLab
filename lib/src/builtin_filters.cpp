// Yerleşik filtreler: ops:: işlevlerini arayüze ve komut satırına açan tanımlar.
// Yeni filtre eklemek = buraya bir define(...) eklemek. Arayüz koduna dokunmak gerekmez.
#include <imglib/FilterRegistry.hpp>
#include <imglib/ops/geometry.hpp>
#include <imglib/ops/point.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace imglib {
namespace {

constexpr const char* kColor = "Renk";
constexpr const char* kGeometry = "Geometri";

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

} // namespace

void addBuiltinFilters(FilterRegistry& registry) {
    addColorFilters(registry);
    addGeometryFilters(registry);
}

void registerBuiltinFilters() {
    static std::once_flag once;
    std::call_once(once, [] { addBuiltinFilters(FilterRegistry::instance()); });
}

} // namespace imglib
