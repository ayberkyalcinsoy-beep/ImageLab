// Görüntü tipleri arası dönüşümler. Eleman başına iş çok küçük: parçalar büyük tutulur.
#include <imglib/Image.hpp>
#include <imglib/parallel.hpp>

#include <cstddef>
#include <cstdint>

namespace imglib {
namespace {

template <PixelType In, PixelType Out, class Fn>
BasicImage<Out> convertRows(const BasicImage<In>& src, Fn fn) {
    if (src.empty()) return {};
    BasicImage<Out> out(src.width(), src.height(), src.channels());
    const std::size_t len = src.rowSize();
    parallelFor(
        0, src.height(),
        [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const In* s = src.row(y);
                Out* d = out.row(y);
                for (std::size_t i = 0; i < len; ++i) d[i] = fn(s[i]);
            }
        },
        rowGrain(src.width(), src.channels(), 0.25));
    return out;
}

} // namespace

ImageF toFloat(const Image& src) {
    return convertRows<std::uint8_t, float>(src, [](std::uint8_t v) { return static_cast<float>(v); });
}

Image toByte(const ImageF& src) {
    return convertRows<float, std::uint8_t>(src, [](float v) { return saturateByte(static_cast<double>(v)); });
}

} // namespace imglib
