#pragma once
// imglib — nokta (piksel başına) işlemler: her çıktı pikseli yalnızca aynı konumdaki girdi pikseline bağlıdır.
//
// Çoğu işlem 256 elemanlı bir arama tablosu (LUT) üretip uygular: her olası bayt değerinin sonucu bir kez
// hesaplanır, sonra her piksel için tek bir dizi okuması yapılır.
// 2 veya 4 kanallı görüntülerde son kanal (alfa) renk işlemlerinden etkilenmez.

#include <imglib/Image.hpp>

#include <array>
#include <cstdint>

namespace imglib {

using Lut = std::array<std::uint8_t, 256>;

} // namespace imglib

namespace imglib::ops {

// Her renk kanalına aynı tabloyu uygular: çıktı = lut[girdi].
[[nodiscard]] Image applyLut(const Image& src, const Lut& lut);

[[nodiscard]] Lut identityLut() noexcept;
[[nodiscard]] Lut invertLut() noexcept;
// çıktı = kontrast · (p − 127.5) + 127.5 + parlaklık   (kontrast ≥ 0; 1 = değişmez)
[[nodiscard]] Lut brightnessContrastLut(double brightness, double contrast);
// çıktı = 255 · (p / 255)^(1/γ)   (γ > 0; γ > 1 aydınlatır, γ < 1 koyulaştırır)
[[nodiscard]] Lut gammaLut(double gamma);
// Değerleri eşit aralıklı `levels` seviyeye indirger (2-256).
[[nodiscard]] Lut posterizeLut(int levels);

// Renk → gri (1 kanal), ITU-R BT.601: 0.299 R + 0.587 G + 0.114 B. Gri girdi aynen kopyalanır.
[[nodiscard]] Image grayscale(const Image& src);
// Gri → RGB (3 eşit kanal); alfa varsa atılır. RGB girdi aynen kopyalanır.
[[nodiscard]] Image toRgb(const Image& src);
// Negatif: 255 − p.
[[nodiscard]] Image invert(const Image& src);
[[nodiscard]] Image brightnessContrast(const Image& src, double brightness, double contrast);
[[nodiscard]] Image gammaCorrection(const Image& src, double gamma);
// Gri değeri ≥ level olan pikseller 255, diğerleri 0 olur (1 kanal çıktı).
[[nodiscard]] Image threshold(const Image& src, int level);
// Sepya tonu (3 kanal çıktı). amount: 0 = değişmez, 1 = tam sepya.
[[nodiscard]] Image sepia(const Image& src, double amount = 1.0);
[[nodiscard]] Image posterize(const Image& src, int levels);

// --- HSV renk uzayı: ton h ∈ [0, 360) derece, doygunluk s ve parlaklık v ∈ [0, 1]

struct Hsv {
    double h = 0.0;
    double s = 0.0;
    double v = 0.0;
};
[[nodiscard]] Hsv rgbToHsv(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept; // gri → h = s = 0
[[nodiscard]] std::array<std::uint8_t, 3> hsvToRgb(const Hsv& hsv) noexcept;        // h her değerde (mod 360)

// Tonu hueShift derece döndürür; doygunluğu ve parlaklığı çarpanla ölçekler (sonuç en çok 1).
// RGB → HSV → RGB gidiş-dönüşü kayıpsızdır: (0, 1, 1) görüntüyü değiştirmez. Gri görüntüde ton ve
// doygunluk yoktur, yalnızca parlaklık ölçeklenir.
[[nodiscard]] Image adjustHsv(const Image& src, double hueShift, double saturation, double value);

} // namespace imglib::ops
