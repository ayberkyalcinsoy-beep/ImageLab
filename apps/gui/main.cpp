// ImageLab — Qt 6 masaüstü uygulaması (Faz 0 iskeleti: boş pencere).
#include <imglib/version.hpp>

#include <QApplication>
#include <QCommandLineParser>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("ImageLab");
    QApplication::setApplicationVersion(imglib::version());

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption shotOpt("screenshot",
        "Pencerenin görüntüsünü dosyaya kaydedip çık (otomatik kontrol için).", "dosya");
    parser.addOption(shotOpt);
    parser.process(app);

    QMainWindow window;
    window.setWindowTitle("ImageLab");
    auto* label = new QLabel(QString("ImageLab %1 — iskelet hazır").arg(imglib::version()));
    label->setAlignment(Qt::AlignCenter);
    window.setCentralWidget(label);
    window.resize(960, 600);

    if (parser.isSet(shotOpt)) {
        // Ekranda göstermeden çiz, dosyaya kaydet, çık.
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        QTimer::singleShot(300, &window, [&] {
            const bool ok = window.grab().save(parser.value(shotOpt));
            QApplication::exit(ok ? 0 : 1);
        });
        return QApplication::exec();
    }

    window.show();
    return QApplication::exec();
}
