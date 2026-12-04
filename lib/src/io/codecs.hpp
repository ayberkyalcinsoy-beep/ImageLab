#pragma once
// Kütüphane içi kodlayıcı / çözücü bildirimleri (dışa açık değil).

#include <imglib/Image.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace imglib::detail {

// PNM (P2/P3 metin, P5/P6 ikili; 8 bit)
[[nodiscard]] bool looksLikePNM(std::span<const std::uint8_t> bytes) noexcept;
[[nodiscard]] Image decodePNM(std::span<const std::uint8_t> bytes);
// Yazılacak tür: Auto → 1-2 kanal P5, 3-4 kanal P6. Gray → her zaman P5 (renkliyse BT.601 parlaklığı,
// ops::grayscale ile aynı formül). Color → her zaman P6 (griyse değer üç kanala yazılır).
enum class PnmKind { Auto, Gray, Color };
[[nodiscard]] std::vector<std::uint8_t> encodePNM(const Image& img, PnmKind kind = PnmKind::Auto);

// BMP (8 bit paletli, 24 bit, 32 bit; sıkıştırmasız)
[[nodiscard]] bool looksLikeBMP(std::span<const std::uint8_t> bytes) noexcept;
// Desteklemediğimiz BMP türlerinde (RLE, 16 bit, ...) nullopt döner → stb_image denenir.
[[nodiscard]] std::optional<Image> decodeBMP(std::span<const std::uint8_t> bytes);
[[nodiscard]] std::vector<std::uint8_t> encodeBMP(const Image& img);

// stb_image / stb_image_write köprüsü
[[nodiscard]] Image decodeWithStb(std::span<const std::uint8_t> bytes);
[[nodiscard]] std::vector<std::uint8_t> encodePNG(const Image& img);
[[nodiscard]] std::vector<std::uint8_t> encodeJPEG(const Image& img, int quality);

// n kanallı ham veriyi (n: 1-4) alfa kanalını beyaz zemine karıştırarak 1 veya 3 kanala indirger.
[[nodiscard]] Image flattenAlpha(const std::uint8_t* data, int width, int height, int channels);

} // namespace imglib::detail
