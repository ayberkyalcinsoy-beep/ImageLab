#pragma once
// imglib — komşuluk işlemleri: konvolüsyon, bulanıklaştırma, keskinleştirme, medyan, kenar bulma.
//
// Görüntü dışına taşan komşular BorderMode'a göre okunur. Ara hesaplar float'ta yapılır,
// sonuç en sonda 0–255'e yuvarlanıp kırpılır. Girdi hiçbir zaman değişmez.

#include <imglib/Image.hpp>
#include <imglib/Kernel.hpp>

#include <span>

namespace imglib::ops {

// --- konvolüsyon

// Genel 2B konvolüsyon (korelasyon biçiminde, bkz. Kernel.hpp). Kanallar ayrı ayrı işlenir.
[[nodiscard]] ImageF convolve(const ImageF& src, const Kernel& k, BorderMode border = BorderMode::Clamp);

// 8 bit sürüm: sonuç = kırp(|Σ| ya da Σ, + offset). absolute: türev çekirdeklerinde negatif yanıtı da gösterir.
[[nodiscard]] Image convolve(const Image& src, const Kernel& k, BorderMode border = BorderMode::Clamp,
                             double offset = 0.0, bool absolute = false);

// Ayrılabilir konvolüsyon: önce satırlar boyunca row, sonra sütunlar boyunca column.
// a×b çekirdek için piksel başına a·b yerine a + b çarpma.
[[nodiscard]] ImageF convolveSeparable(const ImageF& src, std::span<const float> row, std::span<const float> column,
                                       BorderMode border = BorderMode::Clamp);

// --- bulanıklaştırma

inline constexpr int kMaxBlurRadius = 100;
inline constexpr int kMaxMedianRadius = 25;

// (2r+1)² kutu ortalaması. Kayan toplamla hesaplanır: süre yarıçaptan bağımsızdır.
[[nodiscard]] Image boxBlur(const Image& src, int radius, BorderMode border = BorderMode::Clamp);

// Gauss bulanıklığı: ayrılabilir, yarıçap ⌈3σ⌉.
[[nodiscard]] Image gaussianBlur(const Image& src, double sigma, BorderMode border = BorderMode::Clamp);

// Medyan: (2r+1)² komşuluğun ortanca değeri. Kayan histogram (Huang): piksel başına O(r).
[[nodiscard]] Image median(const Image& src, int radius, BorderMode border = BorderMode::Clamp);

// Bilateral: kenarı koruyan yumuşatma. Komşunun ağırlığı = uzaklık Gauss'u (σ uzay) × renk farkı Gauss'u
// (σ renk, RGB'de Öklid uzaklığı). Kenarın öbür yakasındaki pikseller rengi çok farklı olduğu için neredeyse
// hiç sayılmaz: düz bölgeler yumuşar, kenarlar keskin kalır. Pencere yarıçapı ⌈2σ uzay⌉. Alfa değişmez.
inline constexpr double kMaxBilateralSigma = 10.0;
[[nodiscard]] Image bilateral(const Image& src, double sigmaSpace, double sigmaColor);

// --- keskinleştirme

// 3×3 çekirdek: merkez 1 + 4a, dört komşu −a. a = 0 → görüntü değişmez.
[[nodiscard]] Image sharpen(const Image& src, double amount);

// Keskinlik maskesi: çıktı = girdi + amount · (girdi − Gauss(girdi, σ)).
// |fark| < threshold olan yerler (düz bölgedeki gürültü) değişmez.
[[nodiscard]] Image unsharpMask(const Image& src, double sigma, double amount, int threshold = 0);

// --- kenar bulma (renkli girdi önce griye çevrilir; çıktı tek kanal)

enum class EdgeOperator { Sobel, Prewitt };

struct Gradient {
    ImageF gx; // yatay türev: soldan sağa aydınlanınca pozitif
    ImageF gy; // dikey türev: yukarıdan aşağı aydınlanınca pozitif
};

[[nodiscard]] Gradient gradient(const Image& src, EdgeOperator op = EdgeOperator::Sobel,
                                BorderMode border = BorderMode::Reflect);
[[nodiscard]] ImageF magnitude(const Gradient& g); // √(gx² + gy²)

// Gradyan büyüklüğü. normalize: en güçlü kenar 255 olur; değilse doğrudan 0–255'e kırpılır.
[[nodiscard]] Image edges(const Image& src, EdgeOperator op = EdgeOperator::Sobel, bool normalize = true);

// |Laplace|: 4 komşu [0 1 0; 1 −4 1; 0 1 0] ya da köşegenlerle 8 komşu.
[[nodiscard]] Image laplacian(const Image& src, bool diagonals = false, bool normalize = true);

// Canny kenar bulucu (tek kanal 0 / 255, bir piksel kalınlığında kenarlar):
//  1) Gauss bulanıklığı (σ ≤ 0 → atlanır), 2) Sobel ile gradyan büyüklüğü ve yönü,
//  3) en büyük olmayanı bastırma: piksel gradyan yönündeki iki komşusundan güçlü değilse silinir,
//  4) çift eşik + histerezis: büyüklük ≥ high olan kesin kenardır; low ile high arasındakiler ancak bir
//     kesin kenara (8 komşulukla) bağlıysa kalır. Eşikler Sobel büyüklüğü birimindedir (keskin bir
//     basamakta ≈ 4 × ton farkı). low > high verilirse yer değiştirilir.
[[nodiscard]] Image canny(const Image& src, double sigma, double low, double high);

// Kabartma: köşegen yönlü türev × strength + 128 (orta gri).
[[nodiscard]] Image emboss(const Image& src, double strength = 1.0);

// float görüntüyü 8 bite çevirir. normalize: en büyük değer 255'e ölçeklenir (hepsi 0 ise 0 kalır).
[[nodiscard]] Image toByteScaled(const ImageF& src, bool normalize);

} // namespace imglib::ops
