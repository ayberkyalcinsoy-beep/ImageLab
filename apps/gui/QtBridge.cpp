#include "QtBridge.hpp"

#include <imglib/ops/point.hpp>

#include <QPainter>

#include <cstring>

namespace bridge {

QImage toQImage(const imglib::Image& img) {
    if (img.empty()) return {};
    if (img.channels() == 2) return toQImage(imglib::ops::grayscale(img)); // gri + alfa → gri
    const QImage::Format format = img.channels() == 1   ? QImage::Format_Grayscale8
                                  : img.channels() == 3 ? QImage::Format_RGB888
                                                        : QImage::Format_RGBA8888;
    // Önce imglib belleğini sarmalayan geçici bir görünüm, sonra .copy() ile bağımsız kopya.
    const QImage view(img.data(), img.width(), img.height(), static_cast<qsizetype>(img.rowSize()), format);
    return view.copy();
}

imglib::Image fromQImage(const QImage& src) {
    if (src.isNull()) return {};
    const bool gray = src.format() == QImage::Format_Grayscale8 || src.format() == QImage::Format_Grayscale16;
    QImage converted;
    if (gray) {
        converted = src.convertToFormat(QImage::Format_Grayscale8);
    } else if (src.hasAlphaChannel()) {
        converted = QImage(src.size(), QImage::Format_RGB888);
        converted.fill(Qt::white);
        QPainter painter(&converted);
        painter.drawImage(0, 0, src);
    } else {
        converted = src.convertToFormat(QImage::Format_RGB888);
    }
    imglib::Image out(converted.width(), converted.height(), gray ? 1 : 3);
    for (int y = 0; y < converted.height(); ++y) std::memcpy(out.row(y), converted.constScanLine(y), out.rowSize());
    return out;
}

std::filesystem::path toPath(const QString& path) {
    return std::filesystem::path(path.toStdWString());
}

QString text(const std::string& utf8) {
    return QString::fromStdString(utf8);
}

} // namespace bridge
