#pragma once
// Testlerde ortak yardımcılar.
#include <imglib/Image.hpp>

#include <cstdint>
#include <cstdlib>

namespace test {

// Her konumda farklı değer üreten deterministik desen (kayıpsız karşılaştırmalar için).
inline imglib::Image pattern(int w, int h, int ch) {
    imglib::Image img(w, h, ch);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < ch; ++c) img.at(x, y, c) = static_cast<std::uint8_t>((x * 37 + y * 91 + c * 53) % 256);
    return img;
}

// Yumuşak renk geçişi (JPEG gibi kayıplı işlemler için).
inline imglib::Image gradient(int w, int h) {
    imglib::Image img(w, h, 3);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            img.at(x, y, 0) = static_cast<std::uint8_t>(x * 255 / (w - 1));
            img.at(x, y, 1) = static_cast<std::uint8_t>(y * 255 / (h - 1));
            img.at(x, y, 2) = 128;
        }
    return img;
}

// İki görüntü arasındaki ortalama mutlak fark (aynı şekilde olmalılar).
inline double meanAbsDiff(const imglib::Image& a, const imglib::Image& b) {
    double sum = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) sum += std::abs(int(a.data()[i]) - int(b.data()[i]));
    return sum / static_cast<double>(a.size());
}

} // namespace test
