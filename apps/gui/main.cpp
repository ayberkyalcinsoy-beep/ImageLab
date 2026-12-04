// ImageLab — Qt 6 masaüstü uygulaması.
//
//   ImageLab [dosya]                                  görüntüyü açarak başla
//   ImageLab --sample --filter "sepia amount=0.8"     örnek görüntü + seçili filtre
//   ImageLab foto.jpg --apply grayscale --screenshot ekran.png   (otomatik kontrol: çiz, kaydet, çık)
//   ImageLab foto.jpg --recipe tarif.txt --save sonuc.png --screenshot ekran.png
//   ImageLab --sample --filter sepia --compare side --settings-dir ayarlar --screenshot ekran.png
// Sıra: aç → --recipe → --apply... → --filter → --save → --save-recipe → --screenshot
// Ayarlar (son açılanlar, karşılaştırma kipi, açık kategoriler) kullanıcının ImageLab/ImageLab.ini dosyasında.
#include "MainWindow.hpp"
#include "Theme.hpp"

#include <imglib/FilterRegistry.hpp>
#include <imglib/version.hpp>

#include <QApplication>
#include <QCommandLineParser>
#include <QLibraryInfo>
#include <QLocale>
#include <QMessageBox>
#include <QSettings>
#include <QStringList>
#include <QTimer>
#include <QTranslator>

#include <cstdio>

namespace {

// "1280x800" → QSize; hatalıysa geçersiz QSize.
QSize parseSize(const QString& text) {
    const QStringList parts = text.toLower().split(QLatin1Char('x'));
    if (parts.size() != 2) return {};
    bool okW = false;
    bool okH = false;
    const int w = parts[0].toInt(&okW);
    const int h = parts[1].toInt(&okH);
    if (!okW || !okH || w < 400 || h < 300 || w > 7680 || h > 4320) return {};
    return {w, h};
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("ImageLab"));
    QApplication::setApplicationName(QStringLiteral("ImageLab"));
    QApplication::setApplicationVersion(QString::fromUtf8(imglib::version()));
    QSettings::setDefaultFormat(QSettings::IniFormat); // kayıt defteri yerine okunur bir dosya
    theme::apply(app);
    QApplication::setWindowIcon(theme::appIcon());

    // Qt'nin hazır metinleri (dosya diyaloğu, "Tamam" / "İptal", sağ tık menüleri) Türkçe olsun.
    QTranslator qtTranslator;
    if (qtTranslator.load(QLocale(QLocale::Turkish, QLocale::Turkey), QStringLiteral("qtbase"), QStringLiteral("_"),
                          QLibraryInfo::path(QLibraryInfo::TranslationsPath)) ||
        qtTranslator.load(QLocale(QLocale::Turkish, QLocale::Turkey), QStringLiteral("qtbase"), QStringLiteral("_"),
                          QApplication::applicationDirPath() + QStringLiteral("/translations")))
        QApplication::installTranslator(&qtTranslator);

    imglib::registerBuiltinFilters();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("ImageLab — görüntü işleme arayüzü (imglib)"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("dosya"), QStringLiteral("Açılacak görüntü (isteğe bağlı)."),
                                 QStringLiteral("[dosya]"));
    const QCommandLineOption sampleOpt(QStringLiteral("sample"), QStringLiteral("Örnek görüntüyle başla."));
    const QCommandLineOption applyOpt(QStringLiteral("apply"),
                                      QStringLiteral("Başlarken uygulanacak adım; birden çok kez verilebilir."),
                                      QStringLiteral("adım"));
    const QCommandLineOption filterOpt(QStringLiteral("filter"),
                                       QStringLiteral("Seçili filtre ve ayarları, ör. \"gamma gamma=2\"."),
                                       QStringLiteral("adım"));
    const QCommandLineOption recipeOpt(QStringLiteral("recipe"), QStringLiteral("Başlarken uygulanacak tarif dosyası."),
                                       QStringLiteral("dosya"));
    const QCommandLineOption saveOpt(QStringLiteral("save"), QStringLiteral("Sağ paneldeki sonucu dosyaya kaydet."),
                                     QStringLiteral("dosya"));
    const QCommandLineOption saveRecipeOpt(QStringLiteral("save-recipe"),
                                           QStringLiteral("Sonucu üreten adımları tarif dosyasına yaz."),
                                           QStringLiteral("dosya"));
    const QCommandLineOption sizeOpt(QStringLiteral("size"), QStringLiteral("Pencere boyutu, ör. 1280x800."),
                                     QStringLiteral("GxY"));
    const QCommandLineOption compareOpt(QStringLiteral("compare"),
                                        QStringLiteral("Karşılaştırma: split (bölünmüş), side (yan yana) ya da single (tek)."),
                                        QStringLiteral("kip"));
    const QCommandLineOption settingsOpt(QStringLiteral("settings-dir"),
                                         QStringLiteral("Ayarları bu klasörde tut (deneme ve otomatik kontrol için)."),
                                         QStringLiteral("klasör"));
    const QCommandLineOption shotOpt(QStringLiteral("screenshot"),
                                     QStringLiteral("Pencerenin görüntüsünü dosyaya kaydedip çık (otomatik kontrol)."),
                                     QStringLiteral("dosya"));
    parser.addOptions({sampleOpt, recipeOpt, applyOpt, filterOpt, saveOpt, saveRecipeOpt, sizeOpt, compareOpt,
                       settingsOpt, shotOpt});
    parser.process(app);

    // Pencere kurulurken ayarları okur: klasör ondan önce belirlenmeli.
    if (parser.isSet(settingsOpt))
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, parser.value(settingsOpt));

    MainWindow window;
    QStringList errors;
    // Otomatik kontrolde açılan dosya kullanıcının "son açılanlar" listesine girmesin.
    if (parser.isSet(shotOpt)) window.setRecordRecent(false);

    if (parser.isSet(compareOpt)) {
        if (const auto mode = MainWindow::compareModeFromName(parser.value(compareOpt)))
            window.setCompareMode(*mode);
        else
            errors << QStringLiteral("--compare \"%1\": split, side ya da single bekleniyordu.")
                          .arg(parser.value(compareOpt));
    }

    if (parser.isSet(sizeOpt)) {
        const QSize size = parseSize(parser.value(sizeOpt));
        if (size.isValid())
            window.resize(size);
        else
            errors << QStringLiteral("--size \"%1\": GENİŞLİKxYÜKSEKLİK bekleniyordu (ör. 1280x800).")
                          .arg(parser.value(sizeOpt));
    }

    const QStringList files = parser.positionalArguments();
    if (!files.isEmpty()) {
        QString error;
        if (!window.openFile(files.first(), &error)) errors << error;
    } else if (parser.isSet(sampleOpt)) {
        window.openSample();
    }
    if (parser.isSet(recipeOpt)) {
        QString error;
        if (!window.applyRecipe(parser.value(recipeOpt), &error)) errors << QStringLiteral("--recipe: %1").arg(error);
    }
    for (const QString& step : parser.values(applyOpt)) {
        QString error;
        if (!window.applyStep(step.toStdString(), &error))
            errors << QStringLiteral("--apply \"%1\": %2").arg(step, error);
    }
    if (parser.isSet(filterOpt)) {
        QString error;
        if (!window.selectFilter(parser.value(filterOpt).toStdString(), &error))
            errors << QStringLiteral("--filter \"%1\": %2").arg(parser.value(filterOpt), error);
    }
    if (parser.isSet(saveOpt)) {
        QString error;
        if (!window.saveResult(parser.value(saveOpt), 92, &error)) errors << QStringLiteral("--save: %1").arg(error);
    }
    if (parser.isSet(saveRecipeOpt)) {
        QString error;
        if (!window.saveRecipe(parser.value(saveRecipeOpt), &error))
            errors << QStringLiteral("--save-recipe: %1").arg(error);
    }

    if (parser.isSet(shotOpt)) {
        // Otomatik kontrol: hata varsa çıkış kodu 1; yoksa ekranda göstermeden çiz, kaydet, çık.
        if (!errors.isEmpty()) {
            std::fprintf(stderr, "ImageLab: %s\n", errors.join(QStringLiteral("\n")).toUtf8().constData());
            return 1;
        }
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        QTimer::singleShot(300, &window, [&] {
            window.flushPreview();
            const bool ok = window.grab().save(parser.value(shotOpt));
            QApplication::exit(ok ? 0 : 2);
        });
        return QApplication::exec();
    }

    window.show();
    if (!errors.isEmpty()) QMessageBox::warning(&window, QStringLiteral("ImageLab"), errors.join(QStringLiteral("\n\n")));
    return QApplication::exec();
}
