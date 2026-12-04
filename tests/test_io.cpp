// Dosya okuma / yazma: PNM ve BMP (elle yazılan), PNG ve JPEG (stb), Türkçe dosya adları.
#include <imglib/io.hpp>
#include <imglib/ops/point.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <algorithm>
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

using test::gradient;
using test::meanAbsDiff;
using test::pattern;

namespace {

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

TEST(PNM, HugeHeaderWithoutDataFailsBeforeAllocating) {
    // Bozuk dosya taramasında bulundu: 19 baytlık "P6 13000 13000 255" başlığı önce yarım GB ayırıyordu.
    // Veri yetmiyorsa artık ayırmadan "kesik" denir; sınırı aşan başlıkta bile ("çok büyük" yerine).
    for (const char* header : {"P6 13000 13000 255\n", "P6 30000 30000 255\n", "P5 30000 30000 255\nab",
                               "P2 30000 30000 255\n1 2 3", "P3 13000 13000 255\n1"}) {
        try {
            (void)imglib::decode(bytesOf(header));
            ADD_FAILURE() << header;
        } catch (const IOError& e) {
            EXPECT_NE(std::string(e.what()).find("kesik"), std::string::npos) << header << ": " << e.what();
        }
    }
}

TEST(PNM, ExtensionDecidesGrayOrColor) {
    // Arayüz simülasyonunda bulundu: renkli sonuç "x.pgm" adıyla P6 (renkli) yazılıyordu.
    // .pgm her zaman gri (P5), .ppm her zaman renkli (P6), .pnm kanal sayısına göre.
    const TempDir dir;
    const Image color = pattern(7, 5, 3);
    const Image gray = pattern(7, 5, 1);
    const auto magic = [&](const char* name) {
        std::ifstream in(dir.path() / name, std::ios::binary);
        std::string m(2, '\0');
        in.read(m.data(), 2);
        return m;
    };
    imglib::save(color, dir.path() / "renkli.pgm");
    EXPECT_EQ(magic("renkli.pgm"), "P5");
    EXPECT_EQ(imglib::load(dir.path() / "renkli.pgm"), imglib::ops::grayscale(color)); // aynı parlaklık formülü

    imglib::save(gray, dir.path() / "gri.ppm");
    EXPECT_EQ(magic("gri.ppm"), "P6");
    const Image back = imglib::load(dir.path() / "gri.ppm");
    ASSERT_EQ(back.channels(), 3);
    for (int c = 0; c < 3; ++c) EXPECT_EQ(back.at(3, 2, c), gray.at(3, 2));

    imglib::save(color, dir.path() / "a.pnm");
    imglib::save(gray, dir.path() / "b.PNM");
    imglib::save(gray, dir.path() / "c.PGM");
    EXPECT_EQ(magic("a.pnm"), "P6");
    EXPECT_EQ(magic("b.PNM"), "P5");
    EXPECT_EQ(imglib::load(dir.path() / "c.PGM"), gray);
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

TEST(Decode, OnlyPngJpegAndBmpReachStb) {
    // TGA'nın imzası yok: stb'de açık olsaydı bu 24 baytlık çöp 4000×3000'lik bir görüntüye "çözülürdü"
    // (bozuk dosya taramasında 49 bayttan 13621×12320 piksel, 1,4 GB). RLE'de stb eksik veriyi sessizce
    // sıfırla doldurur. Artık tanınmayan biçim.
    std::vector<std::uint8_t> tga{0, 0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0}; // tür 10: RLE sıkıştırmalı RGB
    put16(tga, 4000);
    put16(tga, 3000);
    tga.insert(tga.end(), {24, 0, 1, 2, 3, 4, 5, 6});
    EXPECT_THROW((void)imglib::decode(tga), IOError);
}

TEST(Decode, OversizedHeaderIsRejectedBeforeDecoding) {
    // Başlıktaki boyut sınırı aşıyorsa pikseller hiç çözülmez (eskiden stb önce yüzlerce MB ayırıyordu).
    auto png = imglib::encode(pattern(4, 4, 3), FileFormat::PNG);
    const auto setBE32 = [&png](std::size_t off, std::uint32_t v) {
        for (std::size_t i = 0; i < 4; ++i) png[off + i] = static_cast<std::uint8_t>(v >> (24 - 8 * i));
    };
    // IHDR genişlik ve yükseklik (stb CRC'ye bakmaz). 16000² · 3 bayt stb'nin kendi sınırının (2^30) altında,
    // bizimkinin (2^29 değer) üstünde: stb eskiden 768 MB ayırıp sonra "Corrupt PNG" diyordu.
    setBE32(16, 16000);
    setBE32(20, 16000);
    try {
        (void)imglib::decode(png);
        ADD_FAILURE() << "IOError bekleniyordu";
    } catch (const IOError& e) {
        EXPECT_NE(std::string(e.what()).find("16000×16000"), std::string::npos) << e.what();
    }
    setBE32(16, 30000); // stb'nin sınırı: başlıkta durur, nedeni söyler
    setBE32(20, 30000);
    try {
        (void)imglib::decode(png);
        ADD_FAILURE() << "IOError bekleniyordu";
    } catch (const IOError& e) {
        EXPECT_NE(std::string(e.what()).find("too large"), std::string::npos) << e.what();
    }
    setBE32(16, 40000); // kenar sınırı (32768)
    EXPECT_THROW((void)imglib::decode(png), IOError);
}

namespace {

std::size_t findBytes(const std::vector<std::uint8_t>& v, std::initializer_list<std::uint8_t> what) {
    const auto it = std::search(v.begin(), v.end(), what.begin(), what.end());
    EXPECT_NE(it, v.end());
    return static_cast<std::size_t>(it - v.begin());
}

void setBigEndian(std::vector<std::uint8_t>& v, std::size_t off, std::uint32_t x, int bytes) {
    for (int i = 0; i < bytes; ++i)
        v[off + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(x >> (8 * (bytes - 1 - i)));
}

void expectTruncated(const std::vector<std::uint8_t>& bytes, const char* what) {
    try {
        const Image img = imglib::decode(bytes);
        ADD_FAILURE() << what << ": IOError bekleniyordu, " << img.width() << "×" << img.height() << " çözüldü";
    } catch (const IOError& e) {
        EXPECT_NE(std::string(e.what()).find("kesik"), std::string::npos) << what << ": " << e.what();
    }
}

} // namespace

TEST(Decode, TinyFileCannotClaimHugeImage) {
    // Boyut sınırlara sığsa da veri o boyuta yetmeli. stb eksik veriyi sıfırla (JPEG'de griyle) doldurur ya da
    // belleği veriden önce ayırır: bozuk dosya taramasında 42–766 baytlık JPEG ve BMP'ler 13000×13000'lik
    // görüntülere "çözülüyordu" (1,4 GB), 180 baytlık bir PNG 931 MB ayırtıyordu.
    auto jpg = imglib::encode(gradient(40, 24), FileFormat::JPEG, 80);
    const std::size_t sof = findBytes(jpg, {0xFF, 0xC0}); // SOF0: uzunluk(2) kesinlik(1) yükseklik(2) genişlik(2)
    setBigEndian(jpg, sof + 5, 3000, 2);
    setBigEndian(jpg, sof + 7, 4000, 2);
    expectTruncated(jpg, "JPEG");

    auto png = imglib::encode(pattern(4, 4, 3), FileFormat::PNG);
    setBigEndian(png, 16, 4000, 4); // IHDR genişlik, yükseklik
    setBigEndian(png, 20, 3000, 4);
    expectTruncated(png, "PNG başlığı");

    auto idat = imglib::encode(pattern(4, 4, 3), FileFormat::PNG);
    setBigEndian(idat, findBytes(idat, {'I', 'D', 'A', 'T'}) - 4, 0x37000000, 4); // IDAT uzunluğu: 922 MB
    expectTruncated(idat, "PNG IDAT");

    // stb'ye giden BMP türleri: 1, 4, 16 bit ve OS/2 başlığı; 16 bayt veri.
    for (const auto& [bpp, palette] : {std::pair{1, 2}, std::pair{4, 16}, std::pair{16, 0}}) {
        auto bmp = bmpHeader(4000, 3000, bpp, 54 + 4 * static_cast<std::uint32_t>(palette));
        bmp.resize(bmp.size() + 4 * static_cast<std::size_t>(palette) + 16, 0);
        expectTruncated(bmp, ("BMP " + std::to_string(bpp) + " bit").c_str());
    }
    std::vector<std::uint8_t> os2{'B', 'M'};
    for (std::uint32_t x : {0u, 0u, 26u, 12u}) put32(os2, x); // boyut, ayrılmış, veri ofseti, başlık (12 bayt)
    for (std::uint32_t x : {4000u, 3000u, 1u, 24u}) put16(os2, x);
    os2.resize(os2.size() + 16, 0);
    expectTruncated(os2, "BMP OS/2");

    auto twoBit = bmpHeader(4, 4, 2, 54 + 16); // ne bizim ne stb'nin desteklediği derinlik
    twoBit.resize(twoBit.size() + 16 + 16, 0);
    try {
        (void)imglib::decode(twoBit);
        ADD_FAILURE() << "IOError bekleniyordu";
    } catch (const IOError& e) {
        EXPECT_NE(std::string(e.what()).find("bit derinliği (2)"), std::string::npos) << e.what();
    }
}

TEST(Decode, HighlyCompressedFilesStillOpen) {
    // Veri yeterliliği sınırları geçerli dosyaları reddetmemeli: tek renk, en yüksek sıkıştırma.
    const Image black(3000, 2000, 1);
    EXPECT_EQ(imglib::decode(imglib::encode(black, FileFormat::PNG)), black);
    const auto jpg = imglib::encode(Image(2048, 2048, 1), FileFormat::JPEG, 10);
    EXPECT_LT(jpg.size(), 2048u * 2048u / 32u); // piksel başına 1/32 bayttan az
    const Image back = imglib::decode(jpg);
    EXPECT_EQ(back.width(), 2048);
    EXPECT_EQ(back.height(), 2048);

    // OS/2 başlıklı 2×2, 24 bit (satır 6 + 2 dolgu bayt) ve 1 bit (siyah-beyaz palet) BMP'ler stb'ye gider.
    std::vector<std::uint8_t> os2{'B', 'M'};
    for (std::uint32_t x : {0u, 0u, 26u, 12u}) put32(os2, x);
    for (std::uint32_t x : {2u, 2u, 1u, 24u}) put16(os2, x);
    os2.insert(os2.end(), {0, 0, 255, 0, 255, 0, 0, 0, 255, 0, 0, 255, 255, 255, 0, 0});
    const Image o = imglib::decode(os2);
    EXPECT_EQ(o.width(), 2);
    EXPECT_EQ(o.at(0, 1, 0), 255); // alt satır önce: (0,1) kırmızı
    auto oneBit = bmpHeader(9, 2, 1, 54 + 8, 2); // 9 piksel → 2 bayt → 4'e dolgu
    oneBit.insert(oneBit.end(), {0, 0, 0, 0, 255, 255, 255, 0, 0xFF, 0x80, 0, 0, 0x00, 0x00, 0, 0});
    const Image b = imglib::decode(oneBit);
    EXPECT_EQ(b.width(), 9);
    EXPECT_EQ(b.at(8, 1, 0), 255); // ilk satır (alttaki) dokuzuncu bit = 1 → beyaz
    EXPECT_EQ(b.at(8, 0, 0), 0);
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
