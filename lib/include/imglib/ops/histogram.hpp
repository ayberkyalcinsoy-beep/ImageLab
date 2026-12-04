#pragma once
// imglib — histogram ve histograma dayalı ton düzeltmeleri.
//
// Histogram: her bayt değerinden (0–255) kaç piksel olduğu. Eşitleme ve otomatik kontrast birer arama
// tablosu (LUT) üretir; tablo her renk kanalına uygulanır, alfa kanalı değişmez.

#include <imglib/Image.hpp>
#include <imglib/ops/point.hpp>

#include <array>
#include <cstdint>

namespace imglib {

using Histogram = std::array<std::uint32_t, 256>; // değer → piksel sayısı

} // namespace imglib

namespace imglib::ops {

// Tek kanalın histogramı. Kanal geçersizse std::invalid_argument.
[[nodiscard]] Histogram histogram(const Image& src, int channel);
// Parlaklık histogramı: gri görüntüde kanal 0, renklide BT.601 gri değeri (grayscale ile aynı).
[[nodiscard]] Histogram lumaHistogram(const Image& src);

// Yüzdelik ton aralığı: her iki uçtan toplamın clipPercent'i (0–50) kadar piksel atıldıktan sonra
// kalan en koyu (low) ve en açık (high) değer. clipPercent = 0 → en küçük ve en büyük değer.
struct ToneRange {
    int low;
    int high;
};
[[nodiscard]] ToneRange percentileRange(const Histogram& h, double clipPercent = 0.0);
// Görüntünün renk kanallarının (gri ya da R, G, B birlikte) yüzdelik aralığı.
[[nodiscard]] ToneRange toneRange(const Image& src, double clipPercent = 0.0);

// Eşitleme tablosu: lut[v] = (cdf[v] − cdf_min) / (N − cdf_min) · 255  (cdf: birikimli dağılım).
// Tek tonlu görüntüde birim tablo döner.
[[nodiscard]] Lut equalizationLut(const Histogram& h);

enum class ColorMode {
    Luma,      // parlaklığa göre: pikselin üç kanalına aynı fark eklenir, renk tonu korunur
    PerChannel // her kanal kendi histogramıyla eşitlenir (renkler kayabilir)
};
[[nodiscard]] Image equalize(const Image& src, ColorMode mode = ColorMode::Luma);

// Otomatik kontrast: toneRange(src, clipPercent) doğrusal olarak 0–255'e gerilir. Tüm renk kanallarına
// aynı tablo uygulanır, renk dengesi bozulmaz. Aralık tek değere inerse görüntü değişmez.
[[nodiscard]] Image autoContrast(const Image& src, double clipPercent = 0.0);

} // namespace imglib::ops
