#include <imglib/Kernel.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <string>
#include <utility>

namespace imglib {
namespace {

int checkedSide(int n, const char* what) {
    if (n < 1 || n > kMaxKernelSide || n % 2 == 0)
        throw std::invalid_argument(std::string("imglib::Kernel: ") + what + " 1–" + std::to_string(kMaxKernelSide) +
                                    " aralığında tek sayı olmalı (verilen: " + std::to_string(n) + ")");
    return n;
}

std::vector<float> flatten(std::initializer_list<std::initializer_list<float>> rows, float scale) {
    const std::size_t width = rows.size() == 0 ? 0 : rows.begin()->size();
    std::vector<float> out;
    out.reserve(width * rows.size());
    for (const auto& row : rows) {
        if (row.size() != width) throw std::invalid_argument("imglib::Kernel: tüm satırlar aynı uzunlukta olmalı");
        for (float v : row) out.push_back(v * scale);
    }
    return out;
}

int widthOf(std::initializer_list<std::initializer_list<float>> rows) {
    return rows.size() == 0 ? 0 : static_cast<int>(rows.begin()->size());
}

} // namespace

Kernel::Kernel(int width, int height, std::vector<float> weights)
    : w_(checkedSide(width, "genişlik")), h_(checkedSide(height, "yükseklik")), k_(std::move(weights)) {
    if (k_.size() != static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_))
        throw std::invalid_argument("imglib::Kernel: ağırlık sayısı genişlik × yükseklik olmalı");
    for (float v : k_)
        if (!std::isfinite(v)) throw std::invalid_argument("imglib::Kernel: ağırlıklar sonlu sayı olmalı");
}

Kernel::Kernel(std::initializer_list<std::initializer_list<float>> rows, float scale)
    : Kernel(widthOf(rows), static_cast<int>(rows.size()), flatten(rows, scale)) {}

Kernel Kernel::box(int radius) {
    if (radius < 0 || 2 * radius + 1 > kMaxKernelSide)
        throw std::invalid_argument("imglib::Kernel::box: yarıçap 0–" + std::to_string(kMaxKernelSide / 2) +
                                    " aralığında olmalı");
    const int n = 2 * radius + 1;
    const auto count = static_cast<std::size_t>(n) * static_cast<std::size_t>(n);
    return Kernel(n, n, std::vector<float>(count, 1.0f / static_cast<float>(count)));
}

Kernel Kernel::gaussian(double sigma) {
    const std::vector<float> g = gaussianKernel1D(sigma);
    return outer(g, g);
}

Kernel Kernel::outer(std::span<const float> column, std::span<const float> row) {
    std::vector<float> k;
    k.reserve(column.size() * row.size());
    for (float cy : column)
        for (float rx : row) k.push_back(cy * rx);
    return Kernel(static_cast<int>(row.size()), static_cast<int>(column.size()), std::move(k));
}

float Kernel::sum() const noexcept {
    return std::accumulate(k_.begin(), k_.end(), 0.0f);
}

Kernel Kernel::normalized() const {
    const float s = sum();
    if (std::abs(s) < 1e-12f) return *this;
    std::vector<float> k = k_;
    for (float& v : k) v /= s;
    return Kernel(w_, h_, std::move(k));
}

int gaussianRadius(double sigma) {
    if (!(sigma > 0.0) || !std::isfinite(sigma) || 3.0 * sigma > kMaxKernelSide / 2)
        throw std::invalid_argument("imglib::gaussian: sigma 0 ile " + std::to_string(kMaxKernelSide / 6) +
                                    " arasında olmalı");
    return std::max(1, static_cast<int>(std::ceil(3.0 * sigma)));
}

std::vector<float> gaussianKernel1D(double sigma) {
    const int r = gaussianRadius(sigma);
    std::vector<double> w(static_cast<std::size_t>(2 * r + 1));
    double total = 0.0;
    for (int i = -r; i <= r; ++i) {
        const double v = std::exp(-static_cast<double>(i * i) / (2.0 * sigma * sigma));
        w[static_cast<std::size_t>(i + r)] = v;
        total += v;
    }
    std::vector<float> k(w.size());
    for (std::size_t i = 0; i < w.size(); ++i) k[i] = static_cast<float>(w[i] / total);
    return k;
}

} // namespace imglib
