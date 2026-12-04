#pragma once
// imglib — geometrik dönüşümler: çevirme, 90° döndürme, kırpma, yeniden boyutlandırma.
//
// İşlevler şablondur; tanımları geometry.cpp'dedir ve Image (uint8_t) ile ImageF (float) için
// orada açıkça örneklenir (explicit instantiation). Böylece başlık hafif kalır.

#include <imglib/Image.hpp>

namespace imglib::ops {

enum class Interp {
    Nearest, // en yakın komşu: hızlı, piksel blokları görünür
    Bilinear // bilineer: dört komşunun ağırlıklı ortalaması, yumuşak sonuç
};

template <PixelType T>
[[nodiscard]] BasicImage<T> flipHorizontal(const BasicImage<T>& src);

template <PixelType T>
[[nodiscard]] BasicImage<T> flipVertical(const BasicImage<T>& src);

// quarterTurns > 0: saat yönünde, < 0: tersine (mod 4). 90° ve 270°'de genişlik ile yükseklik yer değiştirir.
template <PixelType T>
[[nodiscard]] BasicImage<T> rotate90(const BasicImage<T>& src, int quarterTurns);

// Sol üst köşesi (x, y) olan width × height dikdörtgen. Görüntü dışına taşarsa std::invalid_argument.
template <PixelType T>
[[nodiscard]] BasicImage<T> crop(const BasicImage<T>& src, int x, int y, int width, int height);

// Yeni boyut geçersizse (≤ 0 veya çok büyük) std::invalid_argument.
template <PixelType T>
[[nodiscard]] BasicImage<T> resize(const BasicImage<T>& src, int width, int height, Interp interp = Interp::Bilinear);

// Keyfi açıyla döndürme (8 bit). degrees > 0: saat yönünde. Ters eşleme: her hedef piksel için kaynaktaki
// karşılığı bulunur ve örneklenir, böylece boşluk kalmaz. expand: tuval döndürülmüş görüntüyü tam
// kapsayacak kadar büyür; değilse boyut aynı kalır, köşeler kırpılır. Kaynak dışına düşen yerler
// `background` rengini alır (alfa kanalı varsa saydam olur). Bilineerde kenarlar da yumuşak geçer.
[[nodiscard]] Image rotate(const Image& src, double degrees, bool expand = true, Interp interp = Interp::Bilinear,
                           std::uint8_t background = 0);

} // namespace imglib::ops
