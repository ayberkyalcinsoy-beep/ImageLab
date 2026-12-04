// Hough doğru dönüşümü ve doğru çizimi.
#include <imglib/ops/hough.hpp>

#include <imglib/ops/point.hpp>
#include <imglib/parallel.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace imglib::ops {

std::vector<HoughLine> houghLines(const Image& edges, int maxLines, int minVotes, int thetaSteps) {
    requireNonEmpty(edges, "houghLines");
    if (maxLines < 1 || minVotes < 1 || thetaSteps < 4 || thetaSteps > 3600)
        throw std::invalid_argument("imglib::houghLines: en az 1 doğru, en az 1 oy, 4–3600 açı adımı olmalı");
    const int w = edges.width();
    const int h = edges.height();
    const int ch = edges.channels();

    // Kenar pikselleri listesi: oylama yalnızca bunlar üzerinden yapılır.
    std::vector<std::array<int, 2>> points;
    for (int y = 0; y < h; ++y) {
        const std::uint8_t* s = edges.row(y);
        for (int x = 0; x < w; ++x)
            if (s[static_cast<std::size_t>(x) * static_cast<std::size_t>(ch)] != 0) points.push_back({x, y});
    }

    const int maxRho = static_cast<int>(std::ceil(std::hypot(w, h)));
    const int rhoBins = 2 * maxRho + 1; // ρ ∈ [−maxRho, maxRho]
    std::vector<double> cosines(static_cast<std::size_t>(thetaSteps));
    std::vector<double> sines(static_cast<std::size_t>(thetaSteps));
    for (int k = 0; k < thetaSteps; ++k) {
        const double theta = std::numbers::pi * k / thetaSteps;
        cosines[static_cast<std::size_t>(k)] = std::cos(theta);
        sines[static_cast<std::size_t>(k)] = std::sin(theta);
    }
    // acc[k · rhoBins + ρ + maxRho]. Her iş parçacığı kendi θ sütunlarına oy yazar: çakışma yok.
    std::vector<int> acc(static_cast<std::size_t>(thetaSteps) * static_cast<std::size_t>(rhoBins), 0);
    const auto cell = [&](int k, int r) -> int& {
        return acc[static_cast<std::size_t>(k) * static_cast<std::size_t>(rhoBins) + static_cast<std::size_t>(r)];
    };
    parallelFor(0, thetaSteps, [&](int k0, int k1) {
        for (int k = k0; k < k1; ++k) {
            const double c = cosines[static_cast<std::size_t>(k)];
            const double s = sines[static_cast<std::size_t>(k)];
            for (const auto& [x, y] : points) ++cell(k, static_cast<int>(std::lround(x * c + y * s)) + maxRho);
        }
    });

    // Yerel tepeler: 3 × 3 komşuluğunun en büyüğü (eşitlikte tarama sırasında önce gelen) ve ≥ minVotes.
    struct Candidate {
        int votes;
        int k;
        int r;
    };
    std::vector<Candidate> candidates;
    for (int k = 0; k < thetaSteps; ++k)
        for (int r = 0; r < rhoBins; ++r) {
            const int v = cell(k, r);
            if (v < minVotes) continue;
            bool peak = true;
            for (int dk = -1; dk <= 1 && peak; ++dk)
                for (int dr = -1; dr <= 1; ++dr) {
                    const int nk = k + dk;
                    const int nr = r + dr;
                    if ((dk == 0 && dr == 0) || nk < 0 || nr < 0 || nk >= thetaSteps || nr >= rhoBins) continue;
                    const int nv = cell(nk, nr);
                    const bool earlier = dk < 0 || (dk == 0 && dr < 0);
                    if (nv > v || (earlier && nv == v)) {
                        peak = false;
                        break;
                    }
                }
            if (peak) candidates.push_back({v, k, r});
        }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) { return a.votes > b.votes; });

    // Seçim: oy sırasıyla; seçilmiş bir doğruya çok yakın olan atlanır. θ ≈ 0 ile θ ≈ 180° aynı doğrultudur
    // (ρ işaret değiştirir), yakınlık bu dönüşle de denenir.
    const double rhoNear = std::max(8.0, 0.02 * maxRho);
    const double thetaNear = 4.0 * std::numbers::pi / 180.0;
    std::vector<HoughLine> lines;
    for (const Candidate& cnd : candidates) {
        const HoughLine line{static_cast<double>(cnd.r - maxRho), std::numbers::pi * cnd.k / thetaSteps, cnd.votes};
        const bool duplicate = std::any_of(lines.begin(), lines.end(), [&](const HoughLine& o) {
            const double dt = std::abs(line.theta - o.theta);
            if (dt < thetaNear && std::abs(line.rho - o.rho) < rhoNear) return true;
            return std::numbers::pi - dt < thetaNear && std::abs(line.rho + o.rho) < rhoNear;
        });
        if (duplicate) continue;
        lines.push_back(line);
        if (static_cast<int>(lines.size()) == maxLines) break;
    }
    return lines;
}

Image drawLines(const Image& src, const std::vector<HoughLine>& lines, std::array<std::uint8_t, 3> color,
                int thickness) {
    requireNonEmpty(src, "drawLines");
    Image dst = toRgb(src);
    const int w = dst.width();
    const int h = dst.height();
    const int t = std::max(1, thickness);
    const auto dot = [&](int cx, int cy) {
        for (int y = cy - (t - 1) / 2; y <= cy + t / 2; ++y)
            for (int x = cx - (t - 1) / 2; x <= cx + t / 2; ++x)
                if (x >= 0 && y >= 0 && x < w && y < h)
                    std::copy(color.begin(), color.end(), dst.row(y) + static_cast<std::size_t>(x) * 3);
    };
    for (const HoughLine& line : lines) {
        const double c = std::cos(line.theta);
        const double s = std::sin(line.theta);
        if (std::abs(s) >= std::abs(c)) { // yataya yakın: her x için bir y
            for (int x = 0; x < w; ++x) dot(x, static_cast<int>(std::lround((line.rho - x * c) / s)));
        } else { // dikeye yakın: her y için bir x
            for (int y = 0; y < h; ++y) dot(static_cast<int>(std::lround((line.rho - y * s) / c)), y);
        }
    }
    return dst;
}

} // namespace imglib::ops
