#pragma once
// imglib — konvolüsyon çekirdeği.
//
// Ağırlıklar satır satır saklanır; genişlik ve yükseklik tek sayıdır, merkez (anchor) ortadadır.
// Uygulama korelasyon biçimindedir: çıktı(x, y) = Σ k(i, j) · girdi(x + i − ax, y + j − ay).
// Simetrik çekirdeklerde (Gauss, kutu, Laplace) konvolüsyonla aynı sonucu verir.

#include <initializer_list>
#include <span>
#include <vector>

namespace imglib {

inline constexpr int kMaxKernelSide = 255; // en büyük çekirdek kenarı (yarıçap 127)

class Kernel {
public:
    // Hatalı tanım (çift / sıfır kenar, eksik ağırlık, sonlu olmayan değer) → std::invalid_argument
    Kernel(int width, int height, std::vector<float> weights);
    // Satır listesinden: Kernel{{1, 2, 1}, {2, 4, 2}, {1, 2, 1}} — her ağırlık scale ile çarpılır.
    Kernel(std::initializer_list<std::initializer_list<float>> rows, float scale = 1.0f);

    [[nodiscard]] static Kernel box(int radius);      // (2r+1)², her ağırlık 1/(2r+1)²
    [[nodiscard]] static Kernel gaussian(double sigma); // 2B Gauss (toplam 1); filtreler ayrılabilir sürümü kullanır
    // Ayrılabilir çekirdeğin 2B hâli: k(x, y) = column[y] · row[x]
    [[nodiscard]] static Kernel outer(std::span<const float> column, std::span<const float> row);

    [[nodiscard]] int width() const noexcept { return w_; }
    [[nodiscard]] int height() const noexcept { return h_; }
    [[nodiscard]] int anchorX() const noexcept { return w_ / 2; }
    [[nodiscard]] int anchorY() const noexcept { return h_ / 2; }
    [[nodiscard]] float at(int x, int y) const noexcept {
        return k_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) + static_cast<std::size_t>(x)];
    }
    [[nodiscard]] std::span<const float> weights() const noexcept { return k_; }
    [[nodiscard]] float sum() const noexcept;
    [[nodiscard]] Kernel normalized() const; // toplamı 1 olacak biçimde böler (toplam 0 ise olduğu gibi)

private:
    int w_;
    int h_;
    std::vector<float> k_;
};

// Gauss çekirdeğinin yarıçapı: ⌈3σ⌉ (ağırlığın %99.7'si içeride), en az 1.
[[nodiscard]] int gaussianRadius(double sigma);

// 1B Gauss çekirdeği, 2·yarıçap + 1 eleman, toplamı 1. σ ≤ 0 ya da çok büyükse std::invalid_argument
[[nodiscard]] std::vector<float> gaussianKernel1D(double sigma);

} // namespace imglib
