// Dosya okuma / yazma: PNM ve BMP (elle yazılan), PNG ve JPEG (stb), Türkçe dosya adları.
#include <imglib/io.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using imglib::FileFormat;
using imglib::Image;
using imglib::IOError;

namespace {

// Her konumda farklı değer üreten deterministik desen (kayıpsız biçimler için).
Image pattern(int w, int h, int ch) {
    Image img(w, h, ch);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < ch; ++c) img.at(x, y, c) = static_cast<std::uint8_t>((x * 37 + y * 91 + c * 53) % 256);
    return img;
}

// Yumuşak geçiş (JPEG kayıplı olduğu için onunla bunu kullan).
Image gradient(int w, int h) {
    Image img(w, h, 3);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            img.at(x, y, 0) = static_cast<std::uint8_t>(x * 255 / (w - 1));
            img.at(x, y, 1) = static_cast<std::uint8_t>(y * 255 / (h - 1));
            img.at(x, y, 2) = 128;
        }
    return img;
}

double meanAbsDiff(const Image& a, const Image& b) {
    double sum = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) sum += std::abs(int(a.data()[i]) - int(b.data()[i]));
    return sum / static_cast<double>(a.size());
}

std::vector<std::uint8_t> bytesOf(const std::string& s) { return {s.begin(), s.end()}; }

void put16(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}

void put32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<std::uint8_t>((x >> (8 * i)) & 0xFF));
}

// Elle BMP başlığı (14 + 40 bayt): testlerde encodeBMP'nin üretmediği türleri kurmak için.
std::vector<std::uint8_t> bmpHeader(std::int32_t w, std::int32_t h, int bpp, std::uint32_t dataOffset,
                                    std::uint32_t colorsUsed = 0) {
    std::vector<std::uint8_t> v{'B', 'M'};
    put32(v, 0); // dosya boyutu (okuyucumuz kullanmaz)
    put32(v, 0);
    put32(v, dataOffset);
    put32(v, 40);
    put32(v, static_cast<std::uint32_t>(w));
    put32(v, static_cast<std::uint32_t>(h));
    put16(v, 1);
    put16(v, static_cast<std::uint32_t>(bpp));
    put32(v, 0); // BI_RGB
    put32(v, 0);
    put32(v, 2835);
    put32(v, 2835);
    put32(v, colorsUsed);
    put32(v, 0);
    return v;
}

// Teste özel geçici klasör; test bitince silinir.
class TempDir {
public:
    TempDir() {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("imglib_" + std::string(info != nullptr ? info->name() : "test") + "_" + std::to_string(stamp));
        fs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    [[nodiscard]] const fs::path& path() const noexcept { return path_; }

private:
    fs::path path_;
};

} // namespace

// ---------------------------------------------------------------- PNM

TEST(PNM, RoundTripGray) {
    const Image img = pattern(7, 5, 1);
    const auto bytes = imglib::encode(img, FileFormat::PNM);
    EXPECT_EQ(bytes[0], 'P');
    EXPECT_EQ(bytes[1], '5');
    EXPECT_EQ(imglib::decode(bytes), img);
}

TEST(PNM, RoundTripColor) {
    const Image img = pattern(7, 5, 3);
    const auto bytes = imglib::encode(img, FileFormat::PNM);
    EXPECT_EQ(bytes[1], '6');
    EXPECT_EQ(imglib::decode(bytes), img);
}

TEST(PNM, AsciiWithComments) {
    const Image img = imglib::decode(bytesOf("P3\n# yorum\n2 1 # satır sonu yorumu\n255\n255 0 0   0 255 7\n"));
    ASSERT_EQ(img.width(), 2);
    ASSERT_EQ(img.height(), 1);
    ASSERT_EQ(img.channels(), 3);
    EXPECT_EQ(img.at(0, 0, 0), 255);
    EXPECT_EQ(img.at(0, 0, 1), 0);
    EXPECT_EQ(img.at(1, 0, 1), 255);
    EXPECT_EQ(img.at(1, 0, 2), 7);
}

TEST(PNM, SmallMaxvalIsScaledTo255) {
    const Image img = imglib::decode(bytesOf("P2 3 1 15\n0 15 7\n"));
    EXPECT_EQ(img.at(0, 0), 0);
    EXPECT_EQ(img.at(1, 0), 255);
    EXPECT_EQ(img.at(2, 0), 119); // round(7 · 255 / 15) = 119
}

TEST(PNM, TruncatedThrows) {
    auto bytes = imglib::encode(pattern(4, 4, 3), FileFormat::PNM);
    bytes.resize(bytes.size() - 5);
    EXPECT_THROW((void)imglib::decode(bytes), IOError);
}

TEST(PNM, BadHeadersThrow) {
    EXPECT_THROW((void)imglib::decode(bytesOf("P6\n-4 4\n255\n")), IOError);
    EXPECT_THROW((void)imglib::decode(bytesOf("P5 4 4 65535\n")), IOError);
    EXPECT_THROW((void)imglib::decode(bytesOf("P6 0 4 255\n")), IOError);
}

// ---------------------------------------------------------------- BMP

TEST(BMP, RoundTripColorWithRowPadding) {
    const Image img = pattern(5, 3, 3); // satır 15 bayt → 16'ya dolgu
    const auto bytes = imglib::encode(img, FileFormat::BMP);
    EXPECT_EQ(bytes[0], 'B');
    EXPECT_EQ(bytes[1], 'M');
    EXPECT_EQ(bytes.size(), 54u + 16u * 3u);
    EXPECT_EQ(imglib::decode(bytes), img);
}

TEST(BMP, RoundTripGrayUsesPalette) {
    const Image img = pattern(6, 4, 1); // satır 6 bayt → 8'e dolgu
    const auto bytes = imglib::encode(img, FileFormat::BMP);
    EXPECT_EQ(bytes.size(), 54u + 1024u + 8u * 4u);
    const Image back = imglib::decode(bytes);
    EXPECT_EQ(back.channels(), 1);
    EXPECT_EQ(back, img);
}

TEST(BMP, TopDownRows) {
    const Image img = pattern(3, 4, 3);
    const auto bytes = imglib::encode(img, FileFormat::BMP);
    constexpr std::ptrdiff_t kHeader = 54;
    constexpr std::ptrdiff_t kStride = 12; // 3 piksel · 3 bayt = 9 → 12
    // Satırları ters sırala, yüksekliği negatif yaz → "üstten alta" BMP
    std::vector<std::uint8_t> flipped(bytes.begin(), bytes.begin() + kHeader);
    for (std::ptrdiff_t r = 3; r >= 0; --r)
        flipped.insert(flipped.end(), bytes.begin() + kHeader + r * kStride, bytes.begin() + kHeader + (r + 1) * kStride);
    const auto negHeight = static_cast<std::uint32_t>(-4);
    for (int i = 0; i < 4; ++i) flipped[22 + i] = static_cast<std::uint8_t>((negHeight >> (8 * i)) & 0xFF);
    EXPECT_EQ(imglib::decode(flipped), img);
}

TEST(BMP, Reads32BitBgra) {
    auto v = bmpHeader(2, 1, 32, 54);
    v.insert(v.end(), {10, 20, 30, 255, 40, 50, 60, 0}); // B G R A
    const Image img = imglib::decode(v);
    ASSERT_EQ(img.channels(), 3);
    EXPECT_EQ(img.at(0, 0, 0), 30);
    EXPECT_EQ(img.at(0, 0, 1), 20);
    EXPECT_EQ(img.at(0, 0, 2), 10);
    EXPECT_EQ(img.at(1, 0, 0), 60);
}

TEST(BMP, ColorPaletteGivesRgb) {
    auto v = bmpHeader(2, 1, 8, 54 + 2 * 4, 2);
    v.insert(v.end(), {0, 0, 255, 0, 255, 0, 0, 0}); // palet: 0 = kırmızı, 1 = mavi (BGRA)
    v.insert(v.end(), {0, 1, 0, 0});                 // pikseller + dolgu
    const Image img = imglib::decode(v);
    ASSERT_EQ(img.channels(), 3);
    EXPECT_EQ(img.at(0, 0, 0), 255);
    EXPECT_EQ(img.at(0, 0, 2), 0);
    EXPECT_EQ(img.at(1, 0, 0), 0);
    EXPECT_EQ(img.at(1, 0, 2), 255);
}

TEST(BMP, UnsupportedVariantFallsBackToStb) {
    // 4 bit paletli BMP'yi kendi okuyucumuz desteklemez → stb_image çözer.
    auto v = bmpHeader(2, 1, 4, 54 + 2 * 4, 2);
    v.insert(v.end(), {0, 0, 255, 0, 255, 0, 0, 0}); // palet: 0 = kırmızı, 1 = mavi
    v.insert(v.end(), {0x01, 0, 0, 0});               // piksel 0 → 0, piksel 1 → 1
    const Image img = imglib::decode(v);
    ASSERT_EQ(img.width(), 2);
    EXPECT_EQ(img.at(0, 0, 0), 255);
    EXPECT_EQ(img.at(1, 0, 2), 255);
}

TEST(BMP, TruncatedThrows) {
    auto bytes = imglib::encode(pattern(4, 4, 3), FileFormat::BMP);
    bytes.resize(bytes.size() - 10);
    EXPECT_THROW((void)imglib::decode(bytes), IOError);
}

// ---------------------------------------------------------------- PNG / JPEG (stb)

TEST(PNG, LosslessRoundTrip) {
    for (int ch : {1, 3}) {
        const Image img = pattern(9, 7, ch);
        const auto bytes = imglib::encode(img, FileFormat::PNG);
        EXPECT_EQ(bytes[1], 'P'); // \x89 P N G
        EXPECT_EQ(imglib::decode(bytes), img) << ch << " kanal";
    }
}

TEST(PNG, AlphaIsBlendedOnWhite) {
    Image rgba(3, 1, 4);
    rgba.at(0, 0, 0) = 255; // kırmızı, tam opak → aynen kalır
    rgba.at(0, 0, 3) = 255;
    rgba.at(1, 0, 3) = 0;   // siyah, tam saydam → beyaz
    rgba.at(2, 0, 3) = 128; // siyah, yarı saydam → orta gri
    const Image img = imglib::decode(imglib::encode(rgba, FileFormat::PNG));
    ASSERT_EQ(img.channels(), 3);
    EXPECT_EQ(img.at(0, 0, 0), 255);
    EXPECT_EQ(img.at(0, 0, 1), 0);
    EXPECT_EQ(img.at(1, 0, 0), 255);
    EXPECT_EQ(img.at(1, 0, 2), 255);
    EXPECT_EQ(img.at(2, 0, 1), 127);

    Image grayAlpha(1, 1, 2); // gri + alfa → tek kanal
    const Image g = imglib::decode(imglib::encode(grayAlpha, FileFormat::PNG));
    EXPECT_EQ(g.channels(), 1);
    EXPECT_EQ(g.at(0, 0), 255);
}

TEST(JPEG, LossyButClose) {
    const Image img = gradient(64, 48);
    const auto bytes = imglib::encode(img, FileFormat::JPEG, 95);
    EXPECT_EQ(bytes[0], 0xFF);
    EXPECT_EQ(bytes[1], 0xD8);
    const Image back = imglib::decode(bytes);
    ASSERT_TRUE(back.sameShape(img));
    EXPECT_LT(meanAbsDiff(img, back), 3.0);
}

TEST(JPEG, LowerQualityIsSmaller) {
    const Image img = pattern(64, 64, 3);
    EXPECT_LT(imglib::encode(img, FileFormat::JPEG, 10).size(), imglib::encode(img, FileFormat::JPEG, 95).size());
}

TEST(Decode, GarbageThrows) {
    EXPECT_THROW((void)imglib::decode(bytesOf("bu bir resim değil")), IOError);
    EXPECT_THROW((void)imglib::decode(std::vector<std::uint8_t>{}), IOError);
}

TEST(Encode, EmptyImageThrows) {
    for (auto f : {FileFormat::PNM, FileFormat::BMP, FileFormat::PNG, FileFormat::JPEG})
        EXPECT_THROW((void)imglib::encode(Image{}, f), std::invalid_argument);
}

// ---------------------------------------------------------------- dosya ve yol

TEST(Format, FromExtensionIgnoresCase) {
    EXPECT_EQ(imglib::formatFromExtension("a.PNG"), FileFormat::PNG);
    EXPECT_EQ(imglib::formatFromExtension("klasor/b.JpEg"), FileFormat::JPEG);
    EXPECT_EQ(imglib::formatFromExtension("c.jpg"), FileFormat::JPEG);
    EXPECT_EQ(imglib::formatFromExtension("d.pgm"), FileFormat::PNM);
    EXPECT_EQ(imglib::formatFromExtension("e.bmp"), FileFormat::BMP);
    EXPECT_THROW((void)imglib::formatFromExtension("f.gif"), IOError);
    EXPECT_THROW((void)imglib::formatFromExtension("uzantisiz"), IOError);
}

TEST(File, SaveLoadWithTurkishNames) {
    const TempDir dir;
    const Image img = pattern(10, 6, 3);
    for (const char8_t* name : {u8"çiçek_ğüşıöç.png", u8"İstanbul ışık.bmp", u8"örnek.ppm"}) {
        const fs::path file = dir.path() / fs::path(name);
        imglib::save(img, file);
        ASSERT_TRUE(fs::exists(file)) << imglib::toUtf8(file);
        EXPECT_EQ(imglib::load(file), img) << imglib::toUtf8(file);
    }
    const fs::path jpg = dir.path() / fs::path(u8"fotoğraf.jpg");
    imglib::save(gradient(32, 32), jpg, 90);
    EXPECT_EQ(imglib::load(jpg).width(), 32);
}

TEST(File, MissingFileThrows) {
    EXPECT_THROW((void)imglib::load("olmayan_dosya_123.png"), IOError);
}

TEST(File, ErrorMessageNamesTheFile) {
    const TempDir dir;
    const fs::path bad = dir.path() / "bozuk.png";
    std::ofstream(bad, std::ios::binary) << "çöp veri";
    try {
        (void)imglib::load(bad);
        FAIL() << "IOError bekleniyordu";
    } catch (const IOError& e) {
        EXPECT_NE(std::string(e.what()).find("bozuk.png"), std::string::npos) << e.what();
    }
}

TEST(File, SaveRejectsEmptyImageAndUnknownExtension) {
    const TempDir dir;
    EXPECT_THROW(imglib::save(Image{}, dir.path() / "a.png"), IOError);
    EXPECT_THROW(imglib::save(Image(1, 1, 1), dir.path() / "a.gif"), IOError);
}

TEST(Path, Utf8RoundTrip) {
    const std::string s = "klasör/çiçek.png";
    EXPECT_EQ(imglib::toUtf8(imglib::pathFromUtf8(s)), s);
}
