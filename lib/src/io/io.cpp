// Dosya okuma / yazma giriş noktaları ve biçim seçimi.
#include <imglib/io.hpp>

#include "codecs.hpp"

#include <algorithm>
#include <fstream>
#include <new>
#include <stdexcept>

namespace imglib {

namespace fs = std::filesystem;

std::string toUtf8(const fs::path& path) {
    const std::u8string s = path.u8string();
    return std::string(s.begin(), s.end());
}

fs::path pathFromUtf8(std::string_view utf8) {
    return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

namespace {

// ".PNG" → ".png" (yalnızca ASCII harfler; uzantılarımız ASCII)
std::string lowerExtension(const fs::path& file) {
    std::string ext = toUtf8(file.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(), [](char c) {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    });
    return ext;
}

} // namespace

FileFormat formatFromExtension(const fs::path& file) {
    const std::string ext = lowerExtension(file);
    if (ext == ".ppm" || ext == ".pgm" || ext == ".pnm") return FileFormat::PNM;
    if (ext == ".bmp") return FileFormat::BMP;
    if (ext == ".png") return FileFormat::PNG;
    if (ext == ".jpg" || ext == ".jpeg") return FileFormat::JPEG;
    throw IOError("Desteklenmeyen dosya uzantısı: " + (ext.empty() ? std::string("(yok)") : ext) +
                  " (desteklenenler: .png .jpg .jpeg .bmp .ppm .pgm .pnm)");
}

const char* formatName(FileFormat format) noexcept {
    switch (format) {
    case FileFormat::PNM: return "PNM";
    case FileFormat::BMP: return "BMP";
    case FileFormat::PNG: return "PNG";
    case FileFormat::JPEG: return "JPEG";
    }
    return "?";
}

Image decode(std::span<const std::uint8_t> bytes) {
    if (bytes.empty()) throw IOError("Görüntü çözülemedi: veri boş");
    if (detail::looksLikePNM(bytes)) return detail::decodePNM(bytes);
    if (detail::looksLikeBMP(bytes)) {
        if (auto img = detail::decodeBMP(bytes)) return std::move(*img);
    }
    return detail::decodeWithStb(bytes);
}

std::vector<std::uint8_t> encode(const Image& img, FileFormat format, int jpegQuality) {
    switch (format) {
    case FileFormat::PNM: return detail::encodePNM(img);
    case FileFormat::BMP: return detail::encodeBMP(img);
    case FileFormat::PNG: return detail::encodePNG(img);
    case FileFormat::JPEG: return detail::encodeJPEG(img, jpegQuality);
    }
    throw IOError("Bilinmeyen dosya biçimi");
}

namespace {

std::vector<std::uint8_t> readAll(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw IOError("Dosya açılamadı: " + toUtf8(file));
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0) throw IOError("Dosya okunamadı: " + toUtf8(file));
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    if (size > 0 && !in.read(reinterpret_cast<char*>(data.data()), size))
        throw IOError("Dosya okunamadı: " + toUtf8(file));
    return data;
}

} // namespace

Image load(const fs::path& file) {
    const std::vector<std::uint8_t> bytes = readAll(file);
    const std::string name = toUtf8(file.filename());
    try {
        return decode(bytes);
    } catch (const IOError& e) {
        throw IOError(name + ": " + e.what());
    } catch (const std::invalid_argument& e) { // Image: boyut sınırı (ör. 8 bit paletli BMP → 3 kanal)
        throw IOError(name + ": " + e.what());
    } catch (const std::bad_alloc&) {
        throw IOError(name + ": bellek yetmedi (görüntü çok büyük)");
    }
}

void save(const Image& img, const fs::path& file, int jpegQuality) {
    if (img.empty()) throw IOError("Boş görüntü kaydedilemez");
    const FileFormat format = formatFromExtension(file);
    // PNM'de uzantı türü belirler: .pgm her zaman gri (P5), .ppm her zaman renkli (P6), .pnm kanala göre.
    const std::string ext = lowerExtension(file);
    const detail::PnmKind kind = ext == ".pgm"   ? detail::PnmKind::Gray
                                 : ext == ".ppm" ? detail::PnmKind::Color
                                                 : detail::PnmKind::Auto;
    const std::vector<std::uint8_t> bytes =
        format == FileFormat::PNM ? detail::encodePNM(img, kind) : encode(img, format, jpegQuality);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) throw IOError("Dosya yazılamadı: " + toUtf8(file));
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out) throw IOError("Dosya yazılamadı: " + toUtf8(file));
}

} // namespace imglib
