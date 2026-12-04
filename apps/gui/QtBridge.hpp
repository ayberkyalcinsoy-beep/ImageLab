#pragma once
// imglib ↔ Qt köprüsü. Arayüzün kütüphaneyle tek temas noktası burasıdır.

#include <imglib/Image.hpp>

#include <QImage>
#include <QString>

#include <filesystem>
#include <string>

namespace bridge {

// imglib::Image → QImage. Derin kopya: kaynak görüntü silinse de QImage güvenle kullanılır.
[[nodiscard]] QImage toQImage(const imglib::Image& img);

// QImage → imglib::Image. Gri biçimler 1, diğerleri 3 kanal olur; alfa beyaz zemine karıştırılır.
[[nodiscard]] imglib::Image fromQImage(const QImage& img);

// Qt yolu → std::filesystem::path. Geniş karakterle geçtiği için Türkçe karakterler korunur.
[[nodiscard]] std::filesystem::path toPath(const QString& path);

// Kütüphanenin UTF-8 metinleri (hata mesajları, filtre adları) → QString.
[[nodiscard]] QString text(const std::string& utf8);

} // namespace bridge
