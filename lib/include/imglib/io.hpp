#pragma once
// imglib — dosya okuma / yazma.
//
// Kendi yazdığımız kodlayıcılar: PNM (PGM/PPM: P2, P3, P5, P6) ve BMP (8/24/32 bit, sıkıştırmasız).
// PNG / JPEG (ve TGA, GIF gibi diğerleri) stb_image ile çözülür; PNG / JPEG stb_image_write ile yazılır.
// Okunan görüntüler 1 (gri) veya 3 (RGB) kanallıdır; alfa kanalı beyaz zemine karıştırılır.

#include <imglib/Image.hpp>

#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace imglib {

// Dosya okuma / yazma / çözme hataları.
struct IOError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

enum class FileFormat { PNM, BMP, PNG, JPEG };

// .ppm .pgm .pnm → PNM, .bmp → BMP, .png → PNG, .jpg .jpeg → JPEG (büyük/küçük harf fark etmez).
// Bilinmeyen uzantı → IOError
[[nodiscard]] FileFormat formatFromExtension(const std::filesystem::path& file);
[[nodiscard]] const char* formatName(FileFormat format) noexcept;

// Bellekteki dosya içeriğini çözer; biçim, dosyanın ilk baytlarından anlaşılır.
[[nodiscard]] Image decode(std::span<const std::uint8_t> bytes);

// Görüntüyü seçilen biçimde kodlar. jpegQuality yalnızca JPEG için (1-100).
[[nodiscard]] std::vector<std::uint8_t> encode(const Image& img, FileFormat format, int jpegQuality = 92);

// Dosyadan oku / dosyaya yaz. Yol std::filesystem::path olduğu için Türkçe karakterli adlar sorunsuzdur.
[[nodiscard]] Image load(const std::filesystem::path& file);
void save(const Image& img, const std::filesystem::path& file, int jpegQuality = 92);

// Yol ↔ UTF-8 metin dönüşümleri (hata mesajları, komut satırı ve arayüz için).
[[nodiscard]] std::string toUtf8(const std::filesystem::path& path);
[[nodiscard]] std::filesystem::path pathFromUtf8(std::string_view utf8);

} // namespace imglib
