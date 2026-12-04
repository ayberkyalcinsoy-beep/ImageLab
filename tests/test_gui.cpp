// Arayüz testleri (Qt Test). Pencere ekransız ("offscreen") açılır ve kullanıcı gibi sürülür:
// filtre seçilir, kaydırıcı oynatılır, düğmelere basılır; sonuç görünümlerden okunur.
#include "ImageView.hpp"
#include "MainWindow.hpp"
#include "ParamPanel.hpp"
#include "QtBridge.hpp"

#include <imglib/FilterRegistry.hpp>
#include <imglib/Pipeline.hpp>
#include <imglib/io.hpp>
#include <imglib/ops/point.hpp>

#include <QAction>
#include <QCheckBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace {

// Pencerenin bileşenlerine nesne adlarıyla erişim.
struct Ui {
    MainWindow& w;

    [[nodiscard]] QTreeWidget* tree() const { return w.findChild<QTreeWidget*>(QStringLiteral("filterTree")); }
    [[nodiscard]] QLineEdit* search() const { return w.findChild<QLineEdit*>(QStringLiteral("filterSearch")); }
    [[nodiscard]] ImageView* before() const { return w.findChild<ImageView*>(QStringLiteral("beforeView")); }
    [[nodiscard]] ImageView* after() const { return w.findChild<ImageView*>(QStringLiteral("afterView")); }
    [[nodiscard]] QString beforeTitle() const {
        return w.findChild<QLabel*>(QStringLiteral("beforeTitle"))->text();
    }
    [[nodiscard]] QString afterTitle() const { return w.findChild<QLabel*>(QStringLiteral("afterTitle"))->text(); }
    [[nodiscard]] ParamPanel* panel() const { return w.findChild<ParamPanel*>(QStringLiteral("paramPanel")); }
    [[nodiscard]] QCheckBox* live() const { return w.findChild<QCheckBox*>(QStringLiteral("livePreview")); }
    [[nodiscard]] QPushButton* button(const char* name) const {
        return w.findChild<QPushButton*>(QString::fromLatin1(name));
    }
    [[nodiscard]] QAction* action(const char* name) const { return w.findChild<QAction*>(QString::fromLatin1(name)); }

    // Ağaçta görünen adıyla filtre seç (kullanıcının tıklaması gibi).
    void select(const QString& name) const {
        const QList<QTreeWidgetItem*> items = tree()->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
        QVERIFY2(!items.isEmpty(), qPrintable(name));
        tree()->setCurrentItem(items.first());
    }
};

int countWhite(const QImage& img) {
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            if (qGray(img.pixel(x, y)) == 255) ++n;
    return n;
}

imglib::Image pattern(int w, int h, int ch) {
    imglib::Image img(w, h, ch);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < ch; ++c) img.at(x, y, c) = static_cast<std::uint8_t>((x * 31 + y * 17 + c * 89) % 256);
    return img;
}

std::filesystem::path pathOf(const QString& p) {
    return bridge::toPath(p);
}

} // namespace

class GuiTest : public QObject {
    Q_OBJECT

private slots:
    // --- imglib ↔ Qt köprüsü
    void bridgeRoundTrip_data() {
        QTest::addColumn<int>("w");
        QTest::addColumn<int>("h");
        QTest::addColumn<int>("ch");
        QTest::newRow("1x1 gri") << 1 << 1 << 1;
        QTest::newRow("3x2 gri (satır 4'e bölünmez)") << 3 << 2 << 1;
        QTest::newRow("3x2 RGB") << 3 << 2 << 3;
        QTest::newRow("33x9 RGB") << 33 << 9 << 3;
    }

    void bridgeRoundTrip() {
        QFETCH(int, w);
        QFETCH(int, h);
        QFETCH(int, ch);
        const imglib::Image src = pattern(w, h, ch);
        const QImage q = bridge::toQImage(src);
        QCOMPARE(q.size(), QSize(w, h));
        QVERIFY(q.format() == (ch == 1 ? QImage::Format_Grayscale8 : QImage::Format_RGB888));
        QVERIFY(bridge::fromQImage(q) == src);
    }

    void bridgeAlphaAndTwoChannels() {
        // Saydam piksel beyaz zemine karışır; sonuç 3 kanal.
        QImage q(2, 1, QImage::Format_ARGB32);
        q.setPixelColor(0, 0, QColor(255, 0, 0, 255));
        q.setPixelColor(1, 0, QColor(0, 0, 0, 0));
        const imglib::Image img = bridge::fromQImage(q);
        QCOMPARE(img.channels(), 3);
        QCOMPARE(int(img.at(0, 0, 0)), 255);
        QCOMPARE(int(img.at(0, 0, 1)), 0);
        QCOMPARE(int(img.at(1, 0, 0)), 255);
        QCOMPARE(int(img.at(1, 0, 2)), 255);

        // Gri + alfa → gri görüntü olarak gösterilir.
        imglib::Image ga(2, 1, 2);
        ga.at(0, 0, 0) = 10;
        ga.at(1, 0, 0) = 200;
        const QImage shown = bridge::toQImage(ga);
        QVERIFY(shown.format() == QImage::Format_Grayscale8);
        QCOMPARE(qGray(shown.pixel(0, 0)), 10);
        QCOMPARE(qGray(shown.pixel(1, 0)), 200);
    }

    // --- pencere
    void startsEmpty() {
        MainWindow w;
        const Ui ui{w};
        QVERIFY(ui.before()->image().isNull());
        QVERIFY(ui.after()->image().isNull());
        QVERIFY(!ui.action("saveAction")->isEnabled());
        QVERIFY(!ui.action("applyAction")->isEnabled());
        QCOMPARE(ui.beforeTitle(), QStringLiteral("Orijinal"));

        int leaves = 0; // ağaçtaki filtre sayısı = kayıt defterindeki filtre sayısı
        for (QTreeWidgetItemIterator it(ui.tree(), QTreeWidgetItemIterator::NoChildren); *it != nullptr; ++it) ++leaves;
        QCOMPARE(leaves, static_cast<int>(imglib::FilterRegistry::instance().size()));
    }

    void selectingFilterShowsPreview() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        QCOMPARE(ui.before()->image().size(), QSize(720, 480));
        ui.select(QStringLiteral("Gri tonlama"));
        const QImage out = ui.after()->image();
        QVERIFY(out.format() == QImage::Format_Grayscale8);
        QVERIFY(ui.afterTitle().contains(QStringLiteral("Gri tonlama")));
        // Görünen sonuç, kütüphanenin doğrudan ürettiğiyle aynı
        const imglib::Image input = bridge::fromQImage(ui.before()->image());
        QVERIFY(bridge::fromQImage(out) == imglib::ops::grayscale(input));
    }

    void sliderUpdatesPreview() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        ui.select(QStringLiteral("Eşikleme"));
        auto* slider = ui.panel()->findChild<QSlider*>();
        auto* spin = ui.panel()->findChild<QSpinBox*>();
        QVERIFY(slider != nullptr && spin != nullptr);
        QCOMPARE(spin->value(), 128); // varsayılan
        const int whiteAt128 = countWhite(ui.after()->image());

        slider->setValue(200); // kaydırıcı → kutu eşlenir, önizleme kısa gecikmeyle yenilenir
        QCOMPARE(spin->value(), 200);
        QTRY_VERIFY(countWhite(ui.after()->image()) < whiteAt128);

        spin->setValue(50); // kutu → kaydırıcı
        QCOMPARE(slider->value(), 50);
        QTRY_VERIFY(countWhite(ui.after()->image()) > whiteAt128);
    }

    void manualPreviewWhenLiveOff() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        ui.select(QStringLiteral("Eşikleme"));
        ui.live()->setChecked(false);
        QVERIFY(!ui.button("previewButton")->isHidden());
        const QImage shown = ui.after()->image();

        ui.panel()->findChild<QSpinBox*>()->setValue(30);
        QTest::qWait(150); // gecikme süresi geçse de önizleme değişmemeli
        QCOMPARE(ui.after()->image(), shown);
        QVERIFY(ui.afterTitle().contains(QStringLiteral("güncel değil")));

        ui.button("previewButton")->click();
        QVERIFY(ui.after()->image() != shown);
        QVERIFY(!ui.afterTitle().contains(QStringLiteral("güncel değil")));
    }

    void applyChainsAndRevert() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        const QImage original = ui.before()->image();
        ui.select(QStringLiteral("Negatif"));
        const QImage negative = ui.after()->image();
        QVERIFY(negative != original);

        ui.button("applyButton")->click(); // sonuç yeni girdi olur
        QCOMPARE(ui.before()->image(), negative);
        QVERIFY(ui.beforeTitle().contains(QStringLiteral("1 adım")));
        QVERIFY(w.isWindowModified());
        QVERIFY(ui.action("revertAction")->isEnabled());

        ui.button("applyButton")->click(); // negatifin negatifi = orijinal (zincirleme)
        QCOMPARE(ui.before()->image(), original);
        QVERIFY(ui.beforeTitle().contains(QStringLiteral("2 adım")));

        ui.action("revertAction")->trigger();
        QCOMPARE(ui.before()->image(), original);
        QCOMPARE(ui.beforeTitle(), QStringLiteral("Orijinal"));
        QVERIFY(!ui.action("revertAction")->isEnabled());
        QVERIFY(!w.isWindowModified());
    }

    void defaultsButtonResets() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        QString error;
        QVERIFY2(w.selectFilter("threshold level=200", &error), qPrintable(error));
        auto* spin = ui.panel()->findChild<QSpinBox*>();
        QCOMPARE(spin->value(), 200);
        ui.button("defaultsButton")->click();
        QCOMPARE(spin->value(), 128);
    }

    void searchFiltersTree() {
        MainWindow w;
        const Ui ui{w};
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::keyClicks(ui.search(), QStringLiteral("gam"));
        QStringList visible;
        for (QTreeWidgetItemIterator it(ui.tree(), QTreeWidgetItemIterator::NoChildren); *it != nullptr; ++it)
            if (!(*it)->isHidden()) visible << (*it)->text(0);
        QCOMPARE(visible, QStringList{QStringLiteral("Gamma düzeltme")});
        const QList<QTreeWidgetItem*> geometry = ui.tree()->findItems(QStringLiteral("Geometri"), Qt::MatchExactly);
        QVERIFY(!geometry.isEmpty() && geometry.first()->isHidden()); // boş kalan kategori de gizlenir

        ui.search()->clear();
        int shown = 0;
        for (QTreeWidgetItemIterator it(ui.tree(), QTreeWidgetItemIterator::NoChildren); *it != nullptr; ++it)
            if (!(*it)->isHidden()) ++shown;
        QCOMPARE(shown, static_cast<int>(imglib::FilterRegistry::instance().size()));
    }

    void invalidSettingsShowError() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        QString error;
        // Ayarlar tek tek geçerli ama sonuç izin verilenden büyük: hata gösterilir, uygulama çökmez.
        QVERIFY2(w.selectFilter("resize width=32768 height=32768", &error), qPrintable(error));
        w.flushPreview();
        QVERIFY(ui.after()->image().isNull());
        QVERIFY(ui.afterTitle().contains(QStringLiteral("hata")));
        QVERIFY(!w.applyStep("resize width=32768 height=32768", &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(ui.beforeTitle(), QStringLiteral("Orijinal")); // girdi değişmedi

        // Aralık dışı ayar: seçim reddedilir, mesaj açıklayıcı
        QVERIFY(!w.selectFilter("gamma gamma=50", &error));
        QVERIFY2(error.contains(QStringLiteral("aralık dışında")), qPrintable(error));
    }

    void savedResultMatchesRecipe() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MainWindow w;
        w.openSample();
        QString error;
        const QString samplePath = dir.filePath(QStringLiteral("örnek.png")); // Türkçe dosya adları
        QVERIFY2(w.saveResult(samplePath, 92, &error), qPrintable(error));    // filtre yok: girdi kaydedilir

        QVERIFY2(w.applyStep("sepia amount=0.5", &error), qPrintable(error));
        QVERIFY2(w.selectFilter("rotate angle=0", &error), qPrintable(error)); // uygulanmamış önizleme de dahil
        const QString outPath = dir.filePath(QStringLiteral("sonuç.png"));
        const QString recipePath = dir.filePath(QStringLiteral("tarif.txt"));
        QVERIFY2(w.saveResult(outPath, 92, &error), qPrintable(error));
        QVERIFY2(w.saveRecipe(recipePath, &error), qPrintable(error));
        QVERIFY(!w.isWindowModified());

        QFile file(recipePath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray text = file.readAll();
        const imglib::Pipeline pipeline =
            imglib::Pipeline::parse(std::string_view(text.constData(), static_cast<std::size_t>(text.size())));
        QCOMPARE(pipeline.size(), std::size_t{2});
        const imglib::Image expected = pipeline.run(imglib::load(pathOf(samplePath))).image;
        const imglib::Image saved = imglib::load(pathOf(outPath));
        QCOMPARE(saved.width(), 480); // 90° döndürüldü
        QVERIFY(saved == expected);
    }
};

QTEST_MAIN(GuiTest)
#include "test_gui.moc"
