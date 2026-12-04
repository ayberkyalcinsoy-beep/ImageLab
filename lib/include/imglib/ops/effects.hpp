#pragma once
// imglib — efektler: gürültü ekleme, hata yaymalı renk azaltma (dithering), piksel mozaiği, vinyet.
// Hepsinde alfa kanalı (varsa) değişmez.

#include <imglib/Image.hpp>

#include <cstdint>

namespace imglib::ops {

enum class NoiseType {
    SaltPepper, // pikselin bir kısmı rastgele siyah ya da beyaz olur (medyan siler)
    Gaussian    // her kanala ortalaması 0, standart sapması σ olan normal gürültü eklenir (Gauss azaltır)
};

// amount: tuz-biberde etkilenen piksel yüzdesi (0–100), Gauss'ta σ (0–255).
// Aynı tohum (seed) aynı gürültüyü verir; sonuç iş parçacığı sayısından bağımsızdır: her satırın rastgele
// sayı üreteci (SplitMix64) tohumdan ve satır numarasından türetilir.
[[nodiscard]] Image addNoise(const Image& src, NoiseType type, double amount, std::uint32_t seed = 1);

// Floyd–Steinberg: her kanal `levels` eşit aralıklı tona indirilir, yuvarlama hatası sağdaki ve alttaki
// komşulara 7/16, 3/16, 5/16, 1/16 oranlarıyla dağıtılır. Böylece az tonla bile ara tonlar nokta
// yoğunluğuyla görünür. Satırlar yılan gibi (bir sağa, bir sola) taranır: yönlü desen oluşmaz.
// color = false → önce griye çevrilir (tek kanal çıktı); true → her renk kanalı ayrı.
[[nodiscard]] Image ditherFloydSteinberg(const Image& src, int levels = 2, bool color = false);

// Görüntüyü block × block karelere böler, her kare kendi ortalama rengine boyanır.
[[nodiscard]] Image pixelate(const Image& src, int block);

// Kenarlara doğru karartma. Merkezden köşeye normalize uzaklık d ∈ [0, 1] (elips, köşe = 1); d ≤ start
// olan yer değişmez, ötesinde çarpan yumuşak bir eğriyle 1 − strength'e iner.
[[nodiscard]] Image vignette(const Image& src, double strength, double start = 0.4);

} // namespace imglib::ops
