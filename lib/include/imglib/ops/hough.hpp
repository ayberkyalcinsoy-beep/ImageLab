#pragma once
// imglib — Hough doğru dönüşümü: kenar piksellerinden düz çizgileri bulur.
//
// Her doğru normal biçimde yazılır: x·cos θ + y·sin θ = ρ (θ ∈ [0°, 180°), ρ sol üst köşeye işaretli
// uzaklık). Her kenar pikseli, içinden geçebilecek bütün doğrulara (her θ için bir ρ) bir oy verir;
// birikim dizisinde çok oy toplayan (ρ, θ) hücreleri görüntüdeki doğrulardır.

#include <imglib/Image.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace imglib::ops {

struct HoughLine {
    double rho = 0.0;   // piksel
    double theta = 0.0; // radyan
    int votes = 0;      // doğru üzerindeki kenar pikseli sayısı
};

// edges: ikili kenar görüntüsü (kanal 0 ≠ 0 kenar; ör. canny çıktısı). θ çözünürlüğü 180° / thetaSteps,
// ρ çözünürlüğü 1 piksel. Birikim dizisinin yerel tepeleri oy sırasıyla alınır; zaten seçilmiş bir doğruya
// çok yakın olanlar (aynı çizginin kopyası) atlanır. En az minVotes oy, en çok maxLines doğru.
[[nodiscard]] std::vector<HoughLine> houghLines(const Image& edges, int maxLines, int minVotes, int thetaSteps = 180);

// Doğruları görüntü boyunca çizer (sonuç RGB).
[[nodiscard]] Image drawLines(const Image& src, const std::vector<HoughLine>& lines,
                              std::array<std::uint8_t, 3> color = {255, 48, 48}, int thickness = 2);

} // namespace imglib::ops
