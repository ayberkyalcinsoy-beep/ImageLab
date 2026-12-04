// ImageLab.ico üreticisi: uygulama logosunu (theme::logo) 16–256 px boyutlarında çizip PNG sıkıştırmalı tek
// bir ICO dosyasına yazar. Logo değişince bir kez çalıştırılır; çıktı depoda durur (apps/gui/resources/).
//   cmake --build build/release --target imagelab_icon
//   build/release/tools/imagelab_icon apps/gui/resources/ImageLab.ico
//
// ICO biçimi: 6 baytlık başlık (ayrılmış 0, tür 1 = simge, görüntü sayısı), her görüntü için 16 baytlık
// dizin girdisi (genişlik, yükseklik — 256 için 0 —, renk sayısı, ayrılmış, düzlem, bit derinliği, veri
// uzunluğu, veri konumu), sonra görüntü verileri. Windows Vista'dan beri girdiler doğrudan PNG olabilir.
#include "Theme.hpp"

#include <QBuffer>
#include <QByteArray>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPixmap>
#include <QString>

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

void put16(QByteArray& out, std::uint32_t v) {
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
}

void put32(QByteArray& out, std::uint32_t v) {
    put16(out, v & 0xFFFFu);
    put16(out, v >> 16);
}

} // namespace

int main(int argc, char* argv[]) {
    qputenv("QT_QPA_PLATFORM", "offscreen"); // pencere açılmaz; QPixmap için yine de bir uygulama nesnesi gerekir
    const QGuiApplication app(argc, argv);
    if (argc != 2) {
        std::fprintf(stderr, "kullanım: imagelab_icon <çıktı.ico>\n");
        return 2;
    }

    const std::vector<int> sizes{16, 20, 24, 32, 40, 48, 64, 256};
    std::vector<QByteArray> images;
    for (const int size : sizes) {
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!theme::logo(size, 1.0).toImage().convertToFormat(QImage::Format_ARGB32).save(&buffer, "PNG")) {
            std::fprintf(stderr, "%d px PNG'ye çevrilemedi\n", size);
            return 1;
        }
        images.push_back(png);
    }

    QByteArray ico;
    put16(ico, 0);
    put16(ico, 1);
    put16(ico, static_cast<std::uint32_t>(sizes.size()));
    auto offset = static_cast<std::uint32_t>(6 + 16 * sizes.size());
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const auto side = static_cast<char>(sizes[i] >= 256 ? 0 : sizes[i]);
        ico.append(side); // genişlik
        ico.append(side); // yükseklik
        ico.append('\0'); // renk sayısı (paletsiz)
        ico.append('\0'); // ayrılmış
        put16(ico, 1);    // düzlem
        put16(ico, 32);   // bit derinliği
        put32(ico, static_cast<std::uint32_t>(images[i].size()));
        put32(ico, offset);
        offset += static_cast<std::uint32_t>(images[i].size());
    }
    for (const QByteArray& png : images) ico.append(png);

    const QString path = QString::fromLocal8Bit(argv[1]);
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(ico) != ico.size()) {
        std::fprintf(stderr, "%s yazılamadı\n", argv[1]);
        return 1;
    }
    std::printf("%s: %zu boyut, %lld bayt\n", argv[1], sizes.size(), static_cast<long long>(ico.size()));
    return 0;
}
