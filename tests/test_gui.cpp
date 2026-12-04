// Arayüz testleri (Qt Test). Pencere ekransız ("offscreen") açılır ve kullanıcı gibi sürülür:
// filtre seçilir, kaydırıcı oynatılır, düğmelere basılır; sonuç görünümlerden okunur.
// Önizleme arka planda hesaplandığı için sonucu okumadan önce flushPreview() ya da QTRY_* kullanılır.
// Ayarlar (son açılanlar, karşılaştırma kipi...) geçici bir klasörde tutulur ve her testten önce silinir.
#include "Delegates.hpp"
#include "EmptyState.hpp"
#include "HistogramView.hpp"
#include "History.hpp"
#include "ImageView.hpp"
#include "MainWindow.hpp"
#include "ParamPanel.hpp"
#include "Previewer.hpp"
#include "QtBridge.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <imglib/FilterRegistry.hpp>
#include <imglib/Pipeline.hpp>
#include <imglib/io.hpp>
#include <imglib/ops/histogram.hpp>
#include <imglib/ops/neighborhood.hpp>
#include <imglib/ops/point.hpp>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QUrl>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

// Pencerenin bileşenlerine nesne adlarıyla erişim.
struct Ui {
    MainWindow& w;

    [[nodiscard]] QTreeWidget* tree() const { return w.findChild<QTreeWidget*>(QStringLiteral("filterTree")); }
    [[nodiscard]] QLineEdit* search() const { return w.findChild<QLineEdit*>(QStringLiteral("filterSearch")); }
    [[nodiscard]] ImageView* before() const { return w.findChild<ImageView*>(QStringLiteral("beforeView")); }
    [[nodiscard]] ImageView* after() const { return w.findChild<ImageView*>(QStringLiteral("afterView")); }
    [[nodiscard]] ImageView* compare() const { return w.findChild<ImageView*>(QStringLiteral("compareView")); }
    // Tuval sayfası: 0 karşılama ekranı, 1 bölünmüş / tek, 2 yan yana
    [[nodiscard]] QStackedWidget* stack() const { return w.findChild<QStackedWidget*>(QStringLiteral("canvasStack")); }
    [[nodiscard]] EmptyState* emptyState() const { return w.findChild<EmptyState*>(QStringLiteral("emptyState")); }
    [[nodiscard]] QString statusHint() const { return w.findChild<QLabel*>(QStringLiteral("statusHint"))->text(); }
    [[nodiscard]] QToolButton* toolButton(const char* name) const {
        return w.findChild<QToolButton*>(QString::fromLatin1(name));
    }
    [[nodiscard]] QString beforeTitle() const {
        return w.findChild<QLabel*>(QStringLiteral("beforeTitle"))->text();
    }
    [[nodiscard]] QString afterTitle() const { return w.findChild<QLabel*>(QStringLiteral("afterTitle"))->text(); }
    [[nodiscard]] ParamPanel* panel() const { return w.findChild<ParamPanel*>(QStringLiteral("paramPanel")); }
    [[nodiscard]] QCheckBox* live() const { return w.findChild<QCheckBox*>(QStringLiteral("livePreview")); }
    [[nodiscard]] QListWidget* history() const { return w.findChild<QListWidget*>(QStringLiteral("historyList")); }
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

// Ekrandaki renk beklenene yakın mı (ölçeklemede yumuşatma birkaç birim oynatabilir).
bool near(QColor shown, QColor expected, int tolerance = 8) {
    return std::abs(shown.red() - expected.red()) <= tolerance && std::abs(shown.green() - expected.green()) <= tolerance &&
           std::abs(shown.blue() - expected.blue()) <= tolerance;
}

// Görüntü pikselinin (ix, iy) görünümdeki yeri.
QPoint viewPoint(const ImageView* view, int ix, int iy) {
    const QRectF r = view->imageRect();
    const double s = r.width() / view->image().width();
    return QPointF(r.left() + (ix + 0.5) * s, r.top() + (iy + 0.5) * s).toPoint();
}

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

// Tek adımlık geçmiş kaydı: "gamma gamma=2" → {adım, süre, mesaj}
History::Record record(const char* stepText) {
    imglib::Pipeline p;
    p.addStep(stepText);
    return {p.steps().front(), 0.0, {}};
}

History::ImagePtr runStep(const History::Record& r, const imglib::Image& input) {
    return std::make_shared<const imglib::Image>(r.step.filter->run(input, r.step.params).image);
}

} // namespace

class GuiTest : public QObject {
    Q_OBJECT

    QTemporaryDir settingsDir_; // kullanıcının gerçek ayarlarına dokunulmaz

private slots:
    void initTestCase() {
        QVERIFY(settingsDir_.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("ImageLabTest"));
        QCoreApplication::setApplicationName(QStringLiteral("ImageLabTest"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
        theme::apply(*qApp); // uygulamadaki gibi: stil sayfası ve palet
        imglib::registerBuiltinFilters();
    }

    void init() { // her test ilk açılıştaki gibi başlar
        QSettings settings;
        settings.clear();
        settings.sync();
    }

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

    // --- geçmiş (pencere olmadan)
    void historyUndoRedo() {
        const imglib::Image original = pattern(8, 6, 3);
        History h;
        h.reset(original);
        for (const char* step : {"invert", "grayscale", "flip direction=1"}) {
            const History::Record r = record(step);
            h.push(r, runStep(r, *h.current()));
        }
        QCOMPARE(h.size(), std::size_t{3});
        QCOMPARE(h.position(), std::size_t{3});
        const imglib::Image last = *h.current();

        h.undo();
        QCOMPARE(h.position(), std::size_t{2});
        QVERIFY(h.canRedo());
        QVERIFY(*h.current() == imglib::ops::grayscale(imglib::ops::invert(original)));
        h.redo();
        QVERIFY(*h.current() == last);
        h.jumpTo(0);
        QVERIFY(*h.current() == original);
        QVERIFY(!h.canUndo());
        QVERIFY(h.pipeline().empty());

        // Geri alınmış hâldeyken yeni adım: ileri alınabilecekler silinir
        h.jumpTo(1);
        const History::Record rotate = record("rotate angle=1");
        h.push(rotate, runStep(rotate, *h.current()));
        QCOMPARE(h.size(), std::size_t{2});
        QVERIFY(!h.canRedo());
        QCOMPARE(h.pipeline().size(), std::size_t{2});
        QCOMPARE(QString::fromStdString(h.pipeline().steps()[1].toString()), QStringLiteral("rotate angle=1"));
        QVERIFY_THROWS_EXCEPTION(std::out_of_range, h.jumpTo(5));
    }

    void historyEvictsAndRecomputes() {
        // Bellek sınırı iki ara sonuç kadar: eskiler atılır, dönülünce yeniden hesaplanır (bayt bayt aynı).
        const imglib::Image original = pattern(64, 48, 3);
        History h(2 * original.size());
        h.reset(original);
        std::vector<imglib::Image> expected{original};
        for (const char* step : {"invert", "gamma gamma=2", "flip", "posterize levels=3", "sepia"}) {
            const History::Record r = record(step);
            History::ImagePtr out = runStep(r, expected.back());
            expected.push_back(*out);
            h.push(r, std::move(out));
            QVERIFY(h.memoryUsed() <= h.memoryBudget());
        }
        QVERIFY(h.isCached(0)); // orijinal hiç atılmaz
        QVERIFY(h.isCached(5)); // o anki görüntü de
        QVERIFY(!h.isCached(1));
        QCOMPARE(h.recomputations(), std::size_t{0});
        for (std::size_t position : {std::size_t{1}, std::size_t{3}, std::size_t{0}, std::size_t{5}, std::size_t{2}}) {
            h.jumpTo(position);
            QVERIFY2(*h.current() == expected[position], qPrintable(QString::number(position)));
            QVERIFY(h.memoryUsed() <= h.memoryBudget());
        }
        QVERIFY(h.recomputations() > 0);
    }

    // --- arka planda önizleme
    void previewerKeepsOnlyLatestRequest() {
        const imglib::Filter* median = imglib::FilterRegistry::instance().find("median");
        QVERIFY(median != nullptr);
        const auto input = std::make_shared<const imglib::Image>(pattern(800, 600, 3));
        Previewer previewer;
        QList<PreviewResult> results;
        QObject::connect(&previewer, &Previewer::finished, &previewer,
                         [&results](const PreviewResult& r) { results << r; });
        const quint64 first = previewer.request(median, {{"radius", 15.0}}, input); // hemen başlar (yavaş)
        (void)previewer.request(median, {{"radius", 2.0}}, input);                  // bekler...
        const quint64 last = previewer.request(median, {{"radius", 1.0}}, input);   // ...ve yerini buna bırakır
        QVERIFY(previewer.isBusy());
        QTRY_VERIFY_WITH_TIMEOUT(!previewer.isBusy(), 20000);
        QTRY_COMPARE(results.size(), 2); // ortadaki istek hiç hesaplanmadı
        QCOMPARE(results[0].request.serial, first);
        QCOMPARE(results[1].request.serial, last);
        QVERIFY(results[1].error.empty());
        QVERIFY(*results[1].image == median->apply(*input, {{"radius", 1.0}}));
        QVERIFY(results[1].histogram.luma == imglib::ops::lumaHistogram(*results[1].image));

        // Hata da sonuç olarak gelir (istisna iş parçacığından dışarı sızmaz)
        const imglib::Filter* resize = imglib::FilterRegistry::instance().find("resize");
        const PreviewResult bad = previewer.computeNow(resize, {{"width", 32768.0}, {"height", 32768.0}}, input);
        QVERIFY(!bad.error.empty());
        QVERIFY(bad.image == nullptr);
    }

    // --- pencere
    void startsEmpty() {
        MainWindow w;
        const Ui ui{w};
        QVERIFY(ui.before()->image().isNull());
        QVERIFY(ui.after()->image().isNull());
        QVERIFY(!ui.action("saveAction")->isEnabled());
        QVERIFY(!ui.action("applyAction")->isEnabled());
        QVERIFY(!ui.action("undoAction")->isEnabled());
        QCOMPARE(ui.beforeTitle(), QStringLiteral("Orijinal"));
        QCOMPARE(ui.history()->count(), 0);
        QCOMPARE(ui.stack()->currentIndex(), 0); // karşılama ekranı
        QVERIFY(w.findChild<QFrame*>(QStringLiteral("floatingBar"))->isHidden());
        auto* hint = w.findChild<QLabel*>(QStringLiteral("statusHint"));
        w.statusBar()->showMessage(QStringLiteral("deneme")); // geçici mesaj ipucunun yerine geçer (üst üste binmez)
        QVERIFY(hint->isHidden());
        w.statusBar()->clearMessage();
        QVERIFY(!hint->isHidden());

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
        w.flushPreview();
        const QImage out = ui.after()->image();
        QVERIFY(out.format() == QImage::Format_Grayscale8);
        QVERIFY(ui.afterTitle().contains(QStringLiteral("Gri tonlama")));
        // Görünen sonuç, kütüphanenin doğrudan ürettiğiyle aynı
        const imglib::Image input = bridge::fromQImage(ui.before()->image());
        QVERIFY(bridge::fromQImage(out) == imglib::ops::grayscale(input));
    }

    void previewIsAsynchronous() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        QString error;
        QVERIFY2(w.selectFilter("median radius=12", &error), qPrintable(error));
        // Seçim hemen döner; hesap arka planda sürer ve başlıkta görünür.
        QVERIFY(w.isPreviewBusy());
        QVERIFY2(ui.afterTitle().contains(QStringLiteral("hesaplanıyor")), qPrintable(ui.afterTitle()));
        QTRY_VERIFY_WITH_TIMEOUT(!w.isPreviewBusy() && !ui.afterTitle().contains(QStringLiteral("hesaplanıyor")),
                                 20000);
        const imglib::Image input = bridge::fromQImage(ui.before()->image());
        const imglib::Filter& median = imglib::FilterRegistry::instance().get("median");
        QVERIFY(bridge::fromQImage(ui.after()->image()) == median.apply(input, {{"radius", 12.0}}));
    }

    void sliderUpdatesPreview() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        ui.select(QStringLiteral("Eşikleme"));
        w.flushPreview();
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
        w.flushPreview();
        ui.live()->setChecked(false);
        QVERIFY(!ui.button("previewButton")->isHidden());
        const QImage shown = ui.after()->image();

        ui.panel()->findChild<QSpinBox*>()->setValue(30);
        QTest::qWait(150); // gecikme süresi geçse de önizleme değişmemeli
        QCOMPARE(ui.after()->image(), shown);
        QVERIFY(ui.afterTitle().contains(QStringLiteral("güncel değil")));

        ui.button("previewButton")->click();
        QTRY_VERIFY(ui.after()->image() != shown);
        QTRY_VERIFY(!ui.afterTitle().contains(QStringLiteral("güncel değil")));
    }

    void applyChainsAndRevert() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        const QImage original = ui.before()->image();
        ui.select(QStringLiteral("Negatif"));
        w.flushPreview();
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
        QVERIFY(ui.action("redoAction")->isEnabled()); // orijinale dönmek de geri alınabilir
    }

    void undoRedoInWindow() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        const QImage original = ui.before()->image();
        QString error;
        QVERIFY2(w.applyStep("invert", &error), qPrintable(error));
        const QImage negative = ui.before()->image();
        QVERIFY2(w.applyStep("grayscale", &error), qPrintable(error));
        const QImage gray = ui.before()->image();
        QCOMPARE(gray.format(), QImage::Format_Grayscale8);
        QCOMPARE(ui.history()->count(), 3); // orijinal + 2 adım
        QCOMPARE(ui.history()->currentRow(), 2);

        ui.action("undoAction")->trigger();
        QCOMPARE(ui.before()->image(), negative);
        QCOMPARE(ui.history()->currentRow(), 1);
        QVERIFY(ui.history()->item(2)->font().italic()); // geri alınan adım soluk ve eğik
        QVERIFY(ui.action("redoAction")->isEnabled());
        QVERIFY2(ui.action("undoAction")->text().contains(QStringLiteral("Negatif")),
                 qPrintable(ui.action("undoAction")->text()));

        ui.action("redoAction")->trigger();
        QCOMPARE(ui.before()->image(), gray);

        ui.history()->setCurrentRow(0); // listeden orijinale atla
        QCOMPARE(ui.before()->image(), original);
        QCOMPARE(ui.beforeTitle(), QStringLiteral("Orijinal"));
        QVERIFY(!w.isWindowModified());

        QVERIFY2(w.applyStep("flip", &error), qPrintable(error)); // ileri alınabilecekler silinir
        QCOMPARE(ui.history()->count(), 2);
        QVERIFY(!ui.action("redoAction")->isEnabled());
        QCOMPARE(w.history().pipeline().size(), std::size_t{1});
    }

    void histogramFollowsResult() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        auto* hist = w.findChild<HistogramView*>(QStringLiteral("histogramView"));
        QVERIFY(hist != nullptr);
        const imglib::Image input = bridge::fromQImage(ui.before()->image());
        QVERIFY(hist->result().luma == imglib::ops::lumaHistogram(input)); // filtre yok: girdinin histogramı

        ui.select(QStringLiteral("Negatif"));
        w.flushPreview();
        const imglib::Image negative = imglib::ops::invert(input);
        for (int c = 0; c < 3; ++c)
            QVERIFY(hist->result().rgb[static_cast<std::size_t>(c)] == imglib::ops::histogram(negative, c));
        QVERIFY(hist->input().luma == imglib::ops::lumaHistogram(input)); // girdi üstte çizgi olarak
        for (std::size_t v = 0; v < 256; ++v) QCOMPARE(hist->result().rgb[0][v], hist->input().rgb[0][255 - v]); // ayna
        QVERIFY(w.findChild<QLabel*>(QStringLiteral("histogramStats"))
                    ->text()
                    .contains(QStringLiteral("ortalama"), Qt::CaseInsensitive));
    }

    void dropOpensFileAndRecipe() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString imagePath = dir.filePath(QStringLiteral("bırak.png"));
        imglib::save(pattern(40, 30, 3), pathOf(imagePath));
        const QString recipePath = dir.filePath(QStringLiteral("tarif.txt"));
        {
            QFile f(recipePath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("invert\nflip direction=1\n");
        }

        MainWindow w;
        const Ui ui{w};
        QString error;
        QVERIFY(!w.openDropped({QUrl::fromLocalFile(recipePath)}, &error)); // görüntü yokken tarif
        QVERIFY(!error.isEmpty());
        QVERIFY(!w.openDropped({QUrl::fromLocalFile(dir.filePath(QStringLiteral("notlar.docx")))}, &error));

        // Desteklenmeyen dosya sürüklenince kabul edilmez
        QMimeData other;
        other.setUrls({QUrl::fromLocalFile(dir.filePath(QStringLiteral("notlar.docx")))});
        QDragEnterEvent reject(QPointF(10, 10), Qt::CopyAction, &other, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &reject);
        QVERIFY(!reject.isAccepted());

        // Gerçek sürükle-bırak olayı: görüntü kabul edilir, bırakınca açılır
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(imagePath)});
        QDragEnterEvent enter(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &drop);
        QTRY_COMPARE(ui.before()->image().size(), QSize(40, 30));

        // Tarif bırakılınca adımlar geçmişe tek tek girer
        QVERIFY2(w.openDropped({QUrl::fromLocalFile(recipePath)}, &error), qPrintable(error));
        QCOMPARE(w.history().size(), std::size_t{2});
        const imglib::Image expected = imglib::Pipeline::parse("invert\nflip direction=1").run(pattern(40, 30, 3)).image;
        QVERIFY(bridge::fromQImage(ui.before()->image()) == expected);
    }

    void zoomIsSynchronized() {
        MainWindow w;
        const Ui ui{w};
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.openSample();
        w.setCompareMode(MainWindow::CompareMode::Side);
        ui.select(QStringLiteral("Negatif"));
        w.flushPreview();
        QCoreApplication::processEvents();
        QCOMPARE(ui.stack()->currentIndex(), 2);
        QVERIFY(ui.before()->isFit() && ui.after()->isFit());

        ui.action("actualSizeAction")->trigger();
        QCOMPARE(ui.before()->zoom(), 1.0);
        QCOMPARE(ui.after()->zoom(), 1.0); // öteki görünüm de
        ui.after()->zoomIn();
        QCOMPARE(ui.before()->zoom(), ImageView::kZoomStep);

        // Sürükleyerek kaydırma da eşitlenir
        const QPointF start = ui.before()->center();
        QTest::mousePress(ui.before(), Qt::LeftButton, {}, QPoint(120, 120));
        QTest::mouseMove(ui.before(), QPoint(60, 100));
        QTest::mouseRelease(ui.before(), Qt::LeftButton, {}, QPoint(60, 100));
        QVERIFY(ui.before()->center() != start);
        QCOMPARE(ui.after()->center(), ui.before()->center());

        // İmlecin altındaki piksel durum çubuğunda
        QTest::mouseMove(ui.after(), ui.after()->rect().center());
        QVERIFY(w.findChild<QLabel*>(QStringLiteral("pixelLabel"))->text().contains(QStringLiteral("sonuç")));

        ui.action("fitAction")->trigger();
        QVERIFY(ui.before()->isFit() && ui.after()->isFit());
        QTest::mouseDClick(ui.after(), Qt::LeftButton, {}, ui.after()->rect().center()); // çift tık: %100
        QCOMPARE(ui.after()->zoom(), 1.0);
        QCOMPARE(ui.before()->zoom(), 1.0);
        QCOMPARE(ui.compare()->zoom(), 1.0); // bölünmüş görünüm de aynı yere bakar
        QCOMPARE(w.findChild<QLabel*>(QStringLiteral("zoomLabel"))->text(), QStringLiteral("%100"));
    }

    void longCanvasTitleIsElided() {
        // Yan yana görünümde sığmayan sonuç başlığı kesilip atılmaz: "…" ile kısalır, tamamı ipucunda.
        MainWindow w;
        const Ui ui{w};
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.openSample();
        w.setCompareMode(MainWindow::CompareMode::Side);
        auto* title = w.findChild<CaptionLabel*>(QStringLiteral("afterTitle"));
        QVERIFY(title != nullptr);

        QString error;
        QVERIFY2(w.selectFilter("invert", &error), qPrintable(error));
        w.flushPreview();
        QCoreApplication::processEvents();
        QCOMPARE(title->shownText(), QStringLiteral("Sonuç Negatif")); // kısa: olduğu gibi
        QVERIFY(!title->isElided());
        QVERIFY(title->toolTip().isEmpty());

        QVERIFY2(w.selectFilter("count_objects", &error), qPrintable(error));
        w.flushPreview();
        QCoreApplication::processEvents();
        QVERIFY2(title->detail().contains(QStringLiteral("nesne")), qPrintable(title->detail()));
        QVERIFY(ui.afterTitle().contains(QStringLiteral("Otsu eşiği"))); // text() her zaman tam metin
        QVERIFY(title->isElided());
        QVERIFY2(title->shownText().endsWith(QChar(0x2026)), qPrintable(title->shownText()));
        QVERIFY(title->shownText().startsWith(QStringLiteral("Sonuç Nesne sayma")));
        QCOMPARE(title->toolTip(), title->title() + QLatin1Char(' ') + title->detail());

        // Pencere daralınca ad kalır, ayrıntı kısalır; ayrıntıya hiç yer kalmazsa ad da kısalır.
        const QString wide = title->shownText();
        w.resize(900, 800);
        QTRY_VERIFY(title->shownText().size() < wide.size());
        QVERIFY(title->shownText().startsWith(QStringLiteral("Sonuç")));
    }

    void splitCompareShowsBothImages() {
        MainWindow w;
        const Ui ui{w};
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.openSample();
        ui.select(QStringLiteral("Negatif"));
        w.flushPreview();
        QCoreApplication::processEvents();
        QCOMPARE(w.shownCompareMode(), MainWindow::CompareMode::Split); // varsayılan
        QCOMPARE(ui.stack()->currentIndex(), 1);
        ImageView* view = ui.compare();
        QVERIFY(view->isSplitShown());
        const QImage input = view->image();
        const QImage result = view->compareImage();
        QCOMPARE(input.size(), QSize(720, 480));
        QVERIFY(bridge::fromQImage(result) == imglib::ops::invert(bridge::fromQImage(input)));

        // Çizginin solunda girdi, sağında sonuç (örnek noktalar gökyüzünde: yatayda tek renk)
        const auto shownAt = [view](int ix, int iy) { return view->grab().toImage().pixelColor(viewPoint(view, ix, iy)); };
        QVERIFY(near(shownAt(180, 140), input.pixelColor(180, 140)));
        QVERIFY(near(shownAt(270, 140), input.pixelColor(270, 140)));
        QVERIFY(near(shownAt(650, 140), result.pixelColor(650, 140)));

        // Çizgiyi sürükleyerek taşı: görüntünün dörtte birine
        const QRectF r = view->imageRect();
        const QPoint from = QPointF(r.left() + r.width() * view->split(), r.center().y() + 80).toPoint();
        const QPoint to = QPointF(r.left() + r.width() * 0.25, r.center().y() + 80).toPoint();
        QSignalSpy spy(view, &ImageView::splitChanged);
        QTest::mousePress(view, Qt::LeftButton, {}, from);
        QTest::mouseMove(view, to);
        QTest::mouseRelease(view, Qt::LeftButton, {}, to);
        QVERIFY(!spy.isEmpty());
        QVERIFY2(std::abs(view->split() - 0.25) < 0.01, qPrintable(QString::number(view->split())));
        QVERIFY(view->isFit()); // sürüklemek kaydırmadı
        QVERIFY(near(shownAt(270, 140), result.pixelColor(270, 140))); // artık çizginin sağında
        QVERIFY(near(shownAt(100, 140), input.pixelColor(100, 140)));
        QVERIFY(ui.statusHint().contains(QStringLiteral("bölme çizgisini")));
    }

    void singleModePeek() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        ui.select(QStringLiteral("Negatif"));
        w.flushPreview();
        ui.action("singleModeAction")->trigger(); // kullanıcı seçimi kaydedilir
        QCOMPARE(w.compareMode(), MainWindow::CompareMode::Single);
        QCOMPARE(QSettings().value(QStringLiteral("view/compare")).toString(), QStringLiteral("single"));
        ImageView* view = ui.compare();
        QVERIFY(!view->isSplitShown());
        QCOMPARE(view->shownImage(), view->compareImage()); // yalnız sonuç

        QToolButton* peek = ui.toolButton("peekButton");
        QVERIFY(!peek->isHidden());
        QTest::mousePress(peek, Qt::LeftButton);
        QCOMPARE(view->shownImage(), view->image()); // basılıyken girdi
        QTest::mouseRelease(peek, Qt::LeftButton);
        QCOMPARE(view->shownImage(), view->compareImage());

        MainWindow again; // seçilen kip sonraki açılışta da geçerli
        QCOMPARE(again.compareMode(), MainWindow::CompareMode::Single);
        QCOMPARE(MainWindow::compareModeFromName(QStringLiteral("SIDE")), MainWindow::CompareMode::Side);
        QVERIFY(!MainWindow::compareModeFromName(QStringLiteral("yan")).has_value());

        // Basılıyken kip değişirse görünüm girdide takılı kalmaz
        QTest::mousePress(peek, Qt::LeftButton);
        ui.action("splitModeAction")->trigger();
        QVERIFY(!peek->isDown());
        QVERIFY(peek->isHidden());
        QVERIFY(view->isSplitShown());
        QTest::mouseRelease(peek, Qt::LeftButton);
        QVERIFY(view->isSplitShown());
    }

    void splitFallsBackWhenSizeChanges() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        QString error;
        QVERIFY2(w.selectFilter("resize width=360 height=240", &error), qPrintable(error));
        w.flushPreview();
        // Boyu değişen sonuç çizgiyle karşılaştırılamaz: yan yana gösterilir, seçim değişmez.
        QCOMPARE(w.compareMode(), MainWindow::CompareMode::Split);
        QCOMPARE(w.shownCompareMode(), MainWindow::CompareMode::Side);
        QCOMPARE(ui.stack()->currentIndex(), 2);
        QVERIFY(!ui.action("splitModeAction")->isEnabled());
        QVERIFY(ui.action("sideModeAction")->isChecked());
        QCOMPARE(ui.after()->image().size(), QSize(360, 240));

        QVERIFY2(w.selectFilter("invert", &error), qPrintable(error));
        w.flushPreview();
        QCOMPARE(w.shownCompareMode(), MainWindow::CompareMode::Split);
        QCOMPARE(ui.stack()->currentIndex(), 1);
        QVERIFY(ui.action("splitModeAction")->isEnabled() && ui.action("splitModeAction")->isChecked());
    }

    void emptyStateAndRecentFiles() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString first = QFileInfo(dir.filePath(QStringLiteral("ilk.png"))).absoluteFilePath();
        const QString second = QFileInfo(dir.filePath(QStringLiteral("ikinci görüntü.png"))).absoluteFilePath();
        const QString third = QFileInfo(dir.filePath(QStringLiteral("üçüncü.png"))).absoluteFilePath();
        imglib::save(pattern(40, 30, 3), pathOf(first));
        imglib::save(pattern(20, 10, 1), pathOf(second));
        imglib::save(pattern(8, 8, 3), pathOf(third));
        {
            MainWindow w;
            const Ui ui{w};
            QVERIFY(ui.emptyState()->recentPaths().isEmpty());
            QString error;
            QVERIFY2(w.openFile(first, &error), qPrintable(error));
            QCOMPARE(ui.stack()->currentIndex(), 1); // görüntü açılınca karşılama ekranı kalkar
            QVERIFY2(w.openFile(second, &error), qPrintable(error));
            w.setRecordRecent(false);
            QVERIFY2(w.openFile(third, &error), qPrintable(error)); // listeye girmez
        }

        MainWindow w; // başka bir açılış: liste ayarlardan gelir, en yeni üstte
        const Ui ui{w};
        QCOMPARE(ui.stack()->currentIndex(), 0);
        QCOMPARE(ui.emptyState()->recentPaths(), (QStringList{second, first}));
        const QList<QAbstractButton*> rows = ui.emptyState()->findChildren<QAbstractButton*>(QStringLiteral("recentFile"));
        QCOMPARE(rows.size(), 2);
        rows.last()->click(); // ilk.png
        QTRY_COMPARE(ui.before()->image().size(), QSize(40, 30));
        QCOMPARE(ui.emptyState()->recentPaths(), (QStringList{first, second})); // yeniden açılan üste çıkar

        // Silinmiş dosya listede gösterilmez
        QVERIFY(QFile::remove(second));
        MainWindow later;
        QCOMPARE(Ui{later}.emptyState()->recentPaths(), QStringList{first});

        ui.emptyState()->findChild<QAbstractButton*>(QStringLiteral("clearRecent"))->click();
        QVERIFY(ui.emptyState()->recentPaths().isEmpty());
        QVERIFY(QSettings().value(QStringLiteral("recent/size"), 0).toInt() == 0);
    }

    void samplesFolderOpensEverySample() {
        // Testler derleme klasöründen çalışır: kaynak ağacındaki samples/ birkaç üst klasörde bulunur.
        const QString folder = MainWindow::samplesFolder();
        QVERIFY2(!folder.isEmpty(), "samples klasörü bulunamadı");
        MainWindow w;
        w.setRecordRecent(false);
        const Ui ui{w};
        QVERIFY(ui.action("samplesAction")->isEnabled());
        const auto* link = ui.emptyState()->findChild<QAbstractButton*>(QStringLiteral("emptySamples"));
        QVERIFY(link != nullptr && !link->isHidden());

        // Her örnek açılır ve bir filtreden geçer: beş biçim, gri / RGB / saydam, Türkçe ad, 32 px – 4K.
        const QStringList files =
            QDir(folder).entryList({QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.bmp"),
                                    QStringLiteral("*.pgm"), QStringLiteral("*.ppm")},
                                   QDir::Files, QDir::Name);
        QCOMPARE(files.size(), 20);
        QVERIFY(files.contains(QStringLiteral("kış_manzarası.jpg")));
        for (const QString& name : files) {
            QString error;
            QVERIFY2(w.openFile(QDir(folder).filePath(name), &error), qPrintable(name + QStringLiteral(": ") + error));
            QVERIFY2(w.applyStep("invert", &error), qPrintable(name + QStringLiteral(": ") + error));
            QCOMPARE(w.history().position(), std::size_t{1});
        }
    }

    void menuMnemonicsAreUnique() {
        // Bir menüde iki öğe aynı Alt harfini kullanırsa harf öğeler arasında gezer, hiçbirini çalıştırmaz.
        MainWindow w;
        const auto* bar = w.findChild<QMenuBar*>();
        QVERIFY(bar != nullptr);
        QList<QPair<QString, QList<QAction*>>> menus{{QStringLiteral("menü çubuğu"), bar->actions()}};
        for (QAction* top : bar->actions())
            if (top->menu() != nullptr) menus.append({top->text(), top->menu()->actions()});
        for (const auto& [where, actions] : menus) {
            QStringList seen;
            for (const QAction* act : actions) {
                if (act->isSeparator()) continue;
                const QString key = QKeySequence::mnemonic(act->text()).toString();
                QVERIFY2(!key.isEmpty(), qPrintable(where + QStringLiteral(": kısayol harfi yok: ") + act->text()));
                QVERIFY2(!seen.contains(key), qPrintable(where + QStringLiteral(": ") + key + QStringLiteral(" iki kez: ") + act->text()));
                seen << key;
            }
        }
    }

    void dragHighlightsDropZone() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString imagePath = dir.filePath(QStringLiteral("sürükle.png"));
        imglib::save(pattern(16, 16, 3), pathOf(imagePath));
        MainWindow w;
        const Ui ui{w};
        auto* zone = ui.emptyState()->findChild<QFrame*>(QStringLiteral("dropZone"));
        QVERIFY(zone != nullptr);

        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(imagePath)});
        QDragEnterEvent enter(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &enter);
        QVERIFY(enter.isAccepted());
        QVERIFY(ui.emptyState()->isDragging());
        QVERIFY(zone->property("dragging").toBool()); // stil sayfası alanı vurgular
        QVERIFY2(ui.statusHint().contains(QStringLiteral("Bırakılınca açılacak: sürükle.png")), qPrintable(ui.statusHint()));

        QDragLeaveEvent leave;
        QApplication::sendEvent(&w, &leave);
        QVERIFY(!ui.emptyState()->isDragging());
        QVERIFY(!zone->property("dragging").toBool());
        QVERIFY(!ui.statusHint().contains(QStringLiteral("Bırakılınca")));
    }

    void filterTreeCategories() {
        const int countRole = FilterItemDelegate::kCountRole;
        QStringList left;
        {
            MainWindow w;
            const Ui ui{w};
            w.resize(1280, 800);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            QTreeWidget* tree = ui.tree();
            QVERIFY(tree->topLevelItemCount() >= 3);
            // İlk açılışta yalnız ilk kategori açık; kategori satırı filtre sayısını taşır.
            for (int i = 0; i < tree->topLevelItemCount(); ++i) {
                QTreeWidgetItem* group = tree->topLevelItem(i);
                QCOMPARE(group->isExpanded(), i == 0);
                QCOMPARE(group->data(0, countRole).toInt(), group->childCount());
            }

            // Kategoriye tıklamak açar / kapar; seçili filtre değişmez.
            ui.select(QStringLiteral("Negatif"));
            QTreeWidgetItem* current = tree->currentItem();
            const auto clickRow = [tree](QTreeWidgetItem* item) {
                tree->scrollToItem(item);
                QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(item).center());
            };
            QTreeWidgetItem* firstGroup = tree->topLevelItem(0);
            QTreeWidgetItem* lastGroup = tree->topLevelItem(tree->topLevelItemCount() - 1);
            clickRow(lastGroup);
            QVERIFY(lastGroup->isExpanded());
            QCOMPARE(tree->currentItem(), current);
            if (current->parent() != firstGroup) { // ilk kategoriyi kapat (seçili filtre başka yerde)
                clickRow(firstGroup);
                QVERIFY(!firstGroup->isExpanded());
            }
            QCOMPARE(tree->currentItem(), current);
            for (int i = 0; i < tree->topLevelItemCount(); ++i)
                if (tree->topLevelItem(i)->isExpanded()) left << tree->topLevelItem(i)->text(0);

            // Arama: kategoride eşleşen sayısı; temizleyince bırakılan düzen geri gelir.
            QTreeWidgetItem* gamma =
                tree->findItems(QStringLiteral("Gamma düzeltme"), Qt::MatchExactly | Qt::MatchRecursive).first();
            QTreeWidgetItem* group = gamma->parent();
            const bool wasExpanded = group->isExpanded();
            QTest::keyClicks(ui.search(), QStringLiteral("gam"));
            QCOMPARE(group->data(0, countRole).toInt(), 1);
            QVERIFY(group->isExpanded());
            ui.search()->clear();
            QCOMPARE(group->data(0, countRole).toInt(), group->childCount());
            QCOMPARE(group->isExpanded(), wasExpanded || group == current->parent());
        }
        MainWindow again; // açık kategoriler hatırlanır
        QTreeWidget* tree = Ui{again}.tree();
        QStringList expanded;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->isExpanded()) expanded << tree->topLevelItem(i)->text(0);
        QCOMPARE(expanded, left);
    }

    void histogramClipping() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        // Çoğu siyah, altta ince bir geçiş şeridi: tek dev tepe geri kalanı ezerdi.
        imglib::Image img(200, 100, 3);
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 200; ++x)
                for (int c = 0; c < 3; ++c) img.at(x, y, c) = y >= 90 ? static_cast<std::uint8_t>(x) : std::uint8_t{0};
        const QString path = dir.filePath(QStringLiteral("tepe.png"));
        imglib::save(img, pathOf(path));

        MainWindow w;
        const Ui ui{w};
        QString error;
        QVERIFY2(w.openFile(path, &error), qPrintable(error));
        auto* hist = w.findChild<HistogramView*>(QStringLiteral("histogramView"));
        QVERIFY(hist->peaksClipped()); // doğrusal ölçekte tepe kırpılır
        ui.toolButton("histogramLog")->click();
        QVERIFY(hist->logScale());
        QVERIFY(!hist->peaksClipped()); // logaritmik ölçekte kırpma yok
        ui.toolButton("histogramRgb")->click();
        QCOMPARE(hist->mode(), HistogramView::Mode::Rgb);
        ui.toolButton("histogramLuma")->click();
        QCOMPARE(hist->mode(), HistogramView::Mode::Luma);

        // Gri görüntüde RGB kipi yok
        const QString grayPath = dir.filePath(QStringLiteral("gri.png"));
        imglib::save(pattern(16, 16, 1), pathOf(grayPath));
        QVERIFY2(w.openFile(grayPath, &error), qPrintable(error));
        QVERIFY(!ui.toolButton("histogramRgb")->isEnabled());
    }

    void kernelGridLayout() {
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        ui.select(QStringLiteral("Özel 3×3 çekirdek"));
        auto* table = ui.panel()->findChild<QWidget*>(QStringLiteral("grid_Ağırlıklar"));
        QVERIFY(table != nullptr);
        auto* grid = qobject_cast<QGridLayout*>(table->layout());
        QVERIFY(grid != nullptr);
        QCOMPARE(grid->rowCount(), 3);
        QCOMPARE(grid->columnCount(), 3);
        QCOMPARE(table->findChildren<QDoubleSpinBox*>().size(), 9);
        QCOMPARE(ui.panel()->findChildren<QSlider*>().size(), 2); // yalnızca bölen ve ofset kaydırıcılı

        // Merkez 5, dört komşu −1 → keskinleştirme (sharpen amount=1 ile bayt bayt aynı)
        const auto cell = [grid](int r, int c) {
            return qobject_cast<QDoubleSpinBox*>(grid->itemAtPosition(r, c)->widget());
        };
        QCOMPARE(cell(1, 2)->objectName(), QStringLiteral("k12"));
        cell(1, 1)->setValue(5);
        for (const auto& [r, c] : {std::pair{0, 1}, std::pair{1, 0}, std::pair{1, 2}, std::pair{2, 1}}) cell(r, c)->setValue(-1);
        QCOMPARE(ui.panel()->params().at("k11"), 5.0);
        w.flushPreview();
        const imglib::Image input = bridge::fromQImage(ui.before()->image());
        QVERIFY(bridge::fromQImage(ui.after()->image()) == imglib::ops::sharpen(input, 1.0));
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

    void applyThenSaveDoesNotApplyTwice() {
        // Uygula'dan sonra seçili filtre kendiliğinden bir kez daha önizlenmez: Kaydet, tarif ve ekran
        // görüntüsü uygulanmış sonucu almalı, filtrenin ikinci kez uygulanmışını değil.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        QString error;
        QVERIFY2(w.applyStep("brightness_contrast brightness=40", &error), qPrintable(error));
        const imglib::Image applied = *w.history().current();
        w.flushPreview();
        QVERIFY(ui.after()->image().isNull() || ui.afterTitle().contains(QStringLiteral("F5")));

        const QString outPath = dir.filePath(QStringLiteral("sonuç.png"));
        const QString recipePath = dir.filePath(QStringLiteral("tarif.txt"));
        QVERIFY2(w.saveResult(outPath, 92, &error), qPrintable(error));
        QVERIFY2(w.saveRecipe(recipePath, &error), qPrintable(error));
        QVERIFY(imglib::load(pathOf(outPath)) == applied);
        QFile file(recipePath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray text = file.readAll();
        QCOMPARE(imglib::Pipeline::parse(std::string_view(text.constData(), static_cast<std::size_t>(text.size()))).size(),
                 std::size_t{1});

        // Ayar değişince ya da F5 ile önizleme yeniden başlar ve kayda girer.
        QVERIFY2(w.selectFilter("brightness_contrast brightness=10", &error), qPrintable(error));
        QVERIFY2(w.saveResult(outPath, 92, &error), qPrintable(error));
        QVERIFY(imglib::load(pathOf(outPath)) != applied);
        QVERIFY2(w.saveRecipe(recipePath, &error), qPrintable(error));
        QFile again(recipePath);
        QVERIFY(again.open(QIODevice::ReadOnly));
        const QByteArray twice = again.readAll();
        QCOMPARE(imglib::Pipeline::parse(std::string_view(twice.constData(), static_cast<std::size_t>(twice.size()))).size(),
                 std::size_t{2});
    }

    void redoAndRecipeDoNotApplyTwice() {
        // Uygula → Geri al → İleri al: varılan hâlin son adımı paneldeki filtre ve ayarların ta kendisi. Önizleme
        // Uygula'dan hemen sonraki gibi bekler; yoksa sonuç ve Kaydet filtrenin iki kez uygulanmışı olurdu
        // (arayüz simülasyonunda bulundu: Canny → Geri al → İleri al → 9610 kenar pikseli, tek Canny 5239).
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MainWindow w;
        const Ui ui{w};
        w.openSample();
        QString error;
        QVERIFY2(w.applyStep("brightness_contrast brightness=40", &error), qPrintable(error));
        const QImage applied = ui.before()->image();

        QVERIFY(w.undo()); // uygulanmadan önceki gibi: filtre yine önizlenir
        w.flushPreview();
        QCOMPARE(ui.after()->image(), applied);

        QVERIFY(w.redo());
        w.flushPreview();
        QCOMPARE(ui.before()->image(), applied);
        QCOMPARE(ui.after()->image(), applied); // ikinci kez uygulanmadı
        QTRY_VERIFY2(ui.afterTitle().contains(QStringLiteral("F5")), qPrintable(ui.afterTitle()));
        const QString outPath = dir.filePath(QStringLiteral("sonuç.png"));
        QVERIFY2(w.saveResult(outPath, 92, &error), qPrintable(error));
        QVERIFY(imglib::load(pathOf(outPath)) == *w.history().current());

        // Geçmiş listesinden gidince de: orijinalde önizleme var, uygulanmış adımda yok.
        ui.history()->setCurrentRow(0);
        w.flushPreview();
        QCOMPARE(ui.after()->image(), applied);
        ui.history()->setCurrentRow(1);
        w.flushPreview();
        QCOMPARE(ui.after()->image(), applied);

        // F5 açık istektir: bilerek bir kez daha önizlenir.
        ui.action("previewAction")->trigger();
        w.flushPreview();
        QVERIFY(ui.after()->image() != applied);

        // Son adımı paneldeki filtre olan bir tarif uygulanınca da sonuç iki kez filtrelenmiş görünmez.
        const QString recipePath = dir.filePath(QStringLiteral("tarif.txt"));
        {
            QFile file(recipePath);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("invert\nbrightness_contrast brightness=40\n");
        }
        w.openSample();
        QVERIFY2(w.selectFilter("brightness_contrast brightness=40", &error), qPrintable(error));
        QVERIFY2(w.applyRecipe(recipePath, &error), qPrintable(error));
        w.flushPreview();
        QCOMPARE(w.history().position(), std::size_t{2});
        QCOMPARE(ui.after()->image(), ui.before()->image());
    }

    void orphanedBackgroundPreviewIsNotSaved() {
        // Geri al arka planda bir önizleme başlatır; o hesap sürerken İleri al + Kaydet. Başka bir girdinin
        // sahipsiz kalan hesabı, bekletilen önizlemeyi başlatmamalı (yoksa kayıt iki kez filtrelenmiş olurdu).
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString input = dir.filePath(QStringLiteral("büyük.png"));
        imglib::save(pattern(2400, 1600, 3), pathOf(input));
        MainWindow w;
        QString error;
        QVERIFY2(w.openFile(input, &error), qPrintable(error));
        QVERIFY2(w.applyStep("bilateral", &error), qPrintable(error)); // yavaş filtre: arka plan işi uzun sürer
        const imglib::Image applied = *w.history().current();

        QVERIFY(w.undo());
        QVERIFY(w.isPreviewBusy()); // olay döngüsü dönmedi: hesap hâlâ sürüyor
        QVERIFY(w.redo());
        const QString outPath = dir.filePath(QStringLiteral("sonuç.png"));
        QVERIFY2(w.saveResult(outPath, 92, &error), qPrintable(error));
        QVERIFY(imglib::load(pathOf(outPath)) == applied);
    }
};

QTEST_MAIN(GuiTest)
#include "test_gui.moc"
