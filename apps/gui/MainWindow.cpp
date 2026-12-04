#include "MainWindow.hpp"

#include "ImageView.hpp"
#include "ParamPanel.hpp"
#include "QtBridge.hpp"

#include <imglib/FilterRegistry.hpp>
#include <imglib/io.hpp>
#include <imglib/version.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <chrono>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

constexpr const char* kImageFilter = "Görüntüler (*.png *.jpg *.jpeg *.bmp *.ppm *.pgm *.pnm);;Tüm dosyalar (*)";
constexpr const char* kRecipeFilter = "Tarif dosyası (*.txt);;Tüm dosyalar (*)";

QString channelName(int channels) {
    switch (channels) {
    case 1: return QObject::tr("gri");
    case 2: return QObject::tr("gri + alfa");
    case 3: return QStringLiteral("RGB");
    case 4: return QStringLiteral("RGBA");
    default: return QObject::tr("%1 kanal").arg(channels);
    }
}

QString describe(const imglib::Image& img) {
    return QStringLiteral("%1 × %2 %3").arg(img.width()).arg(img.height()).arg(channelName(img.channels()));
}

// Uzun işlemlerde kum saati imleci; istisna fırlasa da geri alınır.
class WaitCursor {
public:
    WaitCursor() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~WaitCursor() { QApplication::restoreOverrideCursor(); }
    WaitCursor(const WaitCursor&) = delete;
    WaitCursor& operator=(const WaitCursor&) = delete;
};

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    imglib::registerBuiltinFilters(); // tekrar çağırmak zararsız
    lastDir_ = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);

    previewTimer_ = new QTimer(this);
    previewTimer_->setSingleShot(true);
    previewTimer_->setInterval(40); // kaydırıcı sürüklenirken art arda gelen değişiklikleri birleştir
    connect(previewTimer_, &QTimer::timeout, this, &MainWindow::computePreview);

    createActions();
    createCentral();
    createDock();
    createMenus();
    createToolBar();
    createStatusBar();
    populateFilterTree();

    setWindowTitle(QStringLiteral("ImageLab"));
    resize(1280, 800);
    onFilterChanged(); // açıklama metni + boş ayar paneli
}

// ---------------------------------------------------------------- kurulum

void MainWindow::createActions() {
    QStyle* st = style();

    openAct_ = new QAction(st->standardIcon(QStyle::SP_DialogOpenButton), tr("&Aç…"), this);
    openAct_->setIconText(tr("Aç"));
    openAct_->setShortcut(QKeySequence::Open);
    openAct_->setStatusTip(tr("Bir görüntü dosyası aç"));
    connect(openAct_, &QAction::triggered, this, &MainWindow::openDialog);

    sampleAct_ = new QAction(tr("Ö&rnek görüntü"), this);
    sampleAct_->setStatusTip(tr("Filtreleri denemek için yapay bir örnek görüntü oluştur"));
    connect(sampleAct_, &QAction::triggered, this, [this] {
        if (maybeDiscardChanges()) openSample();
    });

    saveAct_ = new QAction(st->standardIcon(QStyle::SP_DialogSaveButton), tr("&Kaydet…"), this);
    saveAct_->setIconText(tr("Kaydet"));
    saveAct_->setShortcut(QKeySequence::Save);
    saveAct_->setStatusTip(tr("Sağ paneldeki sonucu dosyaya kaydet"));
    connect(saveAct_, &QAction::triggered, this, &MainWindow::saveDialog);

    loadRecipeAct_ = new QAction(tr("Tarif &uygula…"), this);
    loadRecipeAct_->setStatusTip(tr("Bir tarif dosyasındaki adımları geçerli görüntüye uygula"));
    connect(loadRecipeAct_, &QAction::triggered, this, &MainWindow::loadRecipeDialog);

    saveRecipeAct_ = new QAction(tr("&Tarifi kaydet…"), this);
    saveRecipeAct_->setStatusTip(tr("Sonucu üreten adımları komut satırının da okuyabildiği bir tarif dosyasına yaz"));
    connect(saveRecipeAct_, &QAction::triggered, this, &MainWindow::saveRecipeDialog);

    quitAct_ = new QAction(tr("Çı&kış"), this);
    quitAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    connect(quitAct_, &QAction::triggered, this, &QWidget::close);

    previewAct_ = new QAction(st->standardIcon(QStyle::SP_BrowserReload), tr("Ö&nizle"), this);
    previewAct_->setShortcut(QKeySequence(Qt::Key_F5));
    previewAct_->setStatusTip(tr("Seçili filtrenin sonucunu hesapla"));
    connect(previewAct_, &QAction::triggered, this, &MainWindow::computePreview);

    applyAct_ = new QAction(st->standardIcon(QStyle::SP_DialogApplyButton), tr("&Uygula"), this);
    applyAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    applyAct_->setStatusTip(tr("Sonucu kalıcı yap: sonraki filtre bu görüntüye uygulanır"));
    connect(applyAct_, &QAction::triggered, this, &MainWindow::applyCurrent);

    revertAct_ = new QAction(st->standardIcon(QStyle::SP_DialogResetButton), tr("&Orijinale dön"), this);
    revertAct_->setStatusTip(tr("Uygulanan tüm adımları geri al"));
    connect(revertAct_, &QAction::triggered, this, &MainWindow::revertToOriginal);

    fullScreenAct_ = new QAction(tr("&Tam ekran"), this);
    fullScreenAct_->setShortcut(QKeySequence::FullScreen);
    fullScreenAct_->setCheckable(true);
    connect(fullScreenAct_, &QAction::toggled, this, [this](bool on) {
        if (on)
            showFullScreen();
        else
            showNormal();
    });

    aboutAct_ = new QAction(tr("ImageLab &hakkında"), this);
    connect(aboutAct_, &QAction::triggered, this, &MainWindow::showAbout);
    aboutQtAct_ = new QAction(tr("&Qt hakkında"), this);
    connect(aboutQtAct_, &QAction::triggered, qApp, &QApplication::aboutQt);

    openAct_->setObjectName(QStringLiteral("openAction"));
    sampleAct_->setObjectName(QStringLiteral("sampleAction"));
    saveAct_->setObjectName(QStringLiteral("saveAction"));
    loadRecipeAct_->setObjectName(QStringLiteral("loadRecipeAction"));
    saveRecipeAct_->setObjectName(QStringLiteral("saveRecipeAction"));
    previewAct_->setObjectName(QStringLiteral("previewAction"));
    applyAct_->setObjectName(QStringLiteral("applyAction"));
    revertAct_->setObjectName(QStringLiteral("revertAction"));
}

void MainWindow::createCentral() {
    const auto makePane = [](const QString& title, QLabel*& titleLabel, ImageView*& view) {
        auto* pane = new QWidget;
        auto* layout = new QVBoxLayout(pane);
        layout->setContentsMargins(6, 6, 6, 6);
        layout->setSpacing(4);
        titleLabel = new QLabel(title);
        QFont font = titleLabel->font();
        font.setBold(true);
        titleLabel->setFont(font);
        titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // uzun başlık paneli genişletmesin
        view = new ImageView;
        layout->addWidget(titleLabel);
        layout->addWidget(view, 1);
        return pane;
    };

    auto* splitter = new QSplitter(Qt::Horizontal);
    splitter->addWidget(makePane(tr("Orijinal"), beforeTitle_, beforeView_));
    splitter->addWidget(makePane(tr("Sonuç"), afterTitle_, afterView_));
    splitter->setChildrenCollapsible(false);
    // Nesne adları: arayüz testleri bileşenleri bu adlarla bulur.
    beforeTitle_->setObjectName(QStringLiteral("beforeTitle"));
    afterTitle_->setObjectName(QStringLiteral("afterTitle"));
    beforeView_->setObjectName(QStringLiteral("beforeView"));
    afterView_->setObjectName(QStringLiteral("afterView"));
    beforeView_->setPlaceholder(tr("Görüntü yok.\n\nDosya → Aç (Ctrl+O) ile bir görüntü açın\n"
                                   "ya da Dosya → Örnek görüntü ile deneyin."));
    afterView_->setPlaceholder(tr("Filtre sonucu burada görünecek."));
    setCentralWidget(splitter);
}

void MainWindow::createDock() {
    // Üst: arama kutusu + kategorilere ayrılmış filtre ağacı
    auto* top = new QWidget;
    auto* topLayout = new QVBoxLayout(top);
    topLayout->setContentsMargins(6, 6, 6, 0);
    search_ = new QLineEdit;
    search_->setPlaceholderText(tr("Filtre ara…"));
    search_->setClearButtonEnabled(true);
    tree_ = new QTreeWidget;
    tree_->setHeaderHidden(true);
    tree_->setUniformRowHeights(true);
    topLayout->addWidget(search_);
    topLayout->addWidget(tree_, 1);

    // Alt: seçili filtrenin açıklaması, ayarları ve düğmeler
    paramsBox_ = new QGroupBox(tr("Ayarlar"));
    auto* box = new QVBoxLayout(paramsBox_);
    description_ = new QLabel;
    description_->setWordWrap(true);
    QPalette pal = description_->palette();
    pal.setColor(QPalette::WindowText, pal.color(QPalette::PlaceholderText));
    description_->setPalette(pal);
    params_ = new ParamPanel;
    live_ = new QCheckBox(tr("Canlı önizleme"));
    live_->setChecked(true);
    live_->setToolTip(tr("Ayar değiştikçe sonucu hemen hesapla"));
    defaultsButton_ = new QPushButton(tr("Varsayılan"));
    defaultsButton_->setToolTip(tr("Ayarları varsayılan değerlerine döndür"));
    previewButton_ = new QPushButton(tr("Önizle"));
    previewButton_->setToolTip(tr("Sonucu hesapla (F5)"));
    applyButton_ = new QPushButton(applyAct_->icon(), tr("Uygula"));
    applyButton_->setToolTip(tr("Sonucu kalıcı yap (Ctrl+Enter)"));
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(defaultsButton_);
    buttons->addStretch();
    buttons->addWidget(previewButton_);
    buttons->addWidget(applyButton_);
    box->addWidget(description_);
    box->addWidget(params_);
    box->addWidget(live_);
    box->addLayout(buttons);
    search_->setObjectName(QStringLiteral("filterSearch"));
    tree_->setObjectName(QStringLiteral("filterTree"));
    params_->setObjectName(QStringLiteral("paramPanel"));
    live_->setObjectName(QStringLiteral("livePreview"));
    defaultsButton_->setObjectName(QStringLiteral("defaultsButton"));
    previewButton_->setObjectName(QStringLiteral("previewButton"));
    applyButton_->setObjectName(QStringLiteral("applyButton"));

    auto* bottom = new QWidget;
    auto* bottomLayout = new QVBoxLayout(bottom);
    bottomLayout->setContentsMargins(6, 0, 6, 6);
    bottomLayout->addWidget(paramsBox_);
    bottomLayout->addStretch();
    auto* scroll = new QScrollArea;
    scroll->setWidget(bottom);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* split = new QSplitter(Qt::Vertical);
    split->addWidget(top);
    split->addWidget(scroll);
    split->setChildrenCollapsible(false);
    split->setSizes({340, 420});
    split->setMinimumWidth(320);

    dock_ = new QDockWidget(tr("Filtreler"), this);
    dock_->setObjectName(QStringLiteral("filtersDock"));
    dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    dock_->setWidget(split);
    addDockWidget(Qt::LeftDockWidgetArea, dock_);

    connect(search_, &QLineEdit::textChanged, this, &MainWindow::filterTree);
    connect(tree_, &QTreeWidget::currentItemChanged, this, &MainWindow::onFilterChanged);
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        if (!item->data(0, Qt::UserRole).toString().isEmpty()) applyCurrent(); // filtreye çift tık = uygula
    });
    connect(params_, &ParamPanel::paramsChanged, this, &MainWindow::onParamsChanged);
    connect(live_, &QCheckBox::toggled, this, [this](bool on) {
        if (on && isPreviewStale())
            computePreview();
        else
            updateUi();
    });
    connect(defaultsButton_, &QPushButton::clicked, params_, &ParamPanel::resetToDefaults);
    connect(previewButton_, &QPushButton::clicked, this, &MainWindow::computePreview);
    connect(applyButton_, &QPushButton::clicked, this, &MainWindow::applyCurrent);
}

void MainWindow::createMenus() {
    QMenu* file = menuBar()->addMenu(tr("&Dosya"));
    file->addAction(openAct_);
    file->addAction(sampleAct_);
    file->addSeparator();
    file->addAction(saveAct_);
    file->addSeparator();
    file->addAction(loadRecipeAct_);
    file->addAction(saveRecipeAct_);
    file->addSeparator();
    file->addAction(quitAct_);

    QMenu* edit = menuBar()->addMenu(tr("Dü&zen"));
    edit->addAction(previewAct_);
    edit->addAction(applyAct_);
    edit->addSeparator();
    edit->addAction(revertAct_);

    QMenu* view = menuBar()->addMenu(tr("&Görünüm"));
    QAction* dockAct = dock_->toggleViewAction();
    dockAct->setText(tr("&Filtre paneli"));
    view->addAction(dockAct);
    view->addAction(fullScreenAct_);

    QMenu* help = menuBar()->addMenu(tr("&Yardım"));
    help->addAction(aboutAct_);
    help->addAction(aboutQtAct_);
}

void MainWindow::createToolBar() {
    QToolBar* bar = addToolBar(tr("Araçlar"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(openAct_);
    bar->addAction(saveAct_);
    bar->addSeparator();
    bar->addAction(previewAct_);
    bar->addAction(applyAct_);
    bar->addAction(revertAct_);
}

void MainWindow::createStatusBar() {
    // Sol taraf geçici mesajlara ("Açıldı: ...") kalır; filtrenin kendi mesajı sonuç başlığında görünür.
    sizeLabel_ = new QLabel;
    timeLabel_ = new QLabel;
    stepsLabel_ = new QLabel;
    statusBar()->addPermanentWidget(sizeLabel_);
    statusBar()->addPermanentWidget(timeLabel_);
    statusBar()->addPermanentWidget(stepsLabel_);
}

void MainWindow::populateFilterTree() {
    const imglib::FilterRegistry& registry = imglib::FilterRegistry::instance();
    const std::vector<const imglib::Filter*> filters = registry.list();
    QFont bold = tree_->font();
    bold.setBold(true);
    for (const std::string& category : registry.categories()) {
        auto* group = new QTreeWidgetItem(tree_, {bridge::text(category)});
        group->setFlags(Qt::ItemIsEnabled); // kategori seçilemez, yalnızca açılıp kapanır
        group->setFont(0, bold);
        for (const imglib::Filter* filter : filters) {
            if (filter->category() != category) continue;
            auto* item = new QTreeWidgetItem(group, {bridge::text(filter->name())});
            item->setData(0, Qt::UserRole, bridge::text(filter->id()));
            item->setToolTip(0, bridge::text(filter->description()));
        }
    }
    tree_->expandAll();
}

// ---------------------------------------------------------------- dışarıya açık işlemler

bool MainWindow::openFile(const QString& path, QString* error) {
    try {
        imglib::Image image = imglib::load(bridge::toPath(path));
        const QFileInfo info(path);
        lastDir_ = info.absolutePath();
        setDocument(std::move(image), info.fileName(), info.absoluteFilePath());
        statusBar()->showMessage(tr("Açıldı: %1").arg(QDir::toNativeSeparators(info.absoluteFilePath())), 5000);
        return true;
    } catch (const std::exception& e) {
        if (error != nullptr) *error = bridge::text(e.what());
        return false;
    }
}

void MainWindow::openSample() {
    // Filtreleri denemek için yapay sahne: gökyüzü gradyanı, güneş, dağlar, renk şeridi, dama tahtası.
    QImage canvas(720, 480, QImage::Format_RGB32);
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient sky(0, 0, 0, 330);
    sky.setColorAt(0.0, QColor(28, 54, 128));
    sky.setColorAt(1.0, QColor(250, 176, 98));
    p.fillRect(canvas.rect(), sky);

    QRadialGradient sun(QPointF(540, 150), 70);
    sun.setColorAt(0.0, QColor(255, 252, 214));
    sun.setColorAt(1.0, QColor(255, 186, 64));
    p.setPen(Qt::NoPen);
    p.setBrush(sun);
    p.drawEllipse(QPointF(540, 150), 62, 62);

    const QPolygonF distant = {QPointF(0, 320),   QPointF(120, 200), QPointF(230, 280),
                               QPointF(350, 170), QPointF(490, 290), QPointF(610, 215),
                               QPointF(720, 300), QPointF(720, 480), QPointF(0, 480)};
    p.setBrush(QColor(72, 82, 128));
    p.drawPolygon(distant);
    const QPolygonF hills = {QPointF(0, 380),   QPointF(160, 280), QPointF(310, 365), QPointF(440, 300),
                             QPointF(580, 385), QPointF(720, 320), QPointF(720, 480), QPointF(0, 480)};
    p.setBrush(QColor(38, 112, 72));
    p.drawPolygon(hills);

    for (int i = 0; i < 12; ++i) { // renk şeridi: ton testleri
        p.setBrush(QColor::fromHsv(i * 30, 210, 235));
        p.drawRect(QRectF(24 + i * 57.0, 404, 50, 52));
    }
    for (int y = 0; y < 8; ++y) // dama tahtası: keskinlik ve ölçekleme testleri
        for (int x = 0; x < 8; ++x) p.fillRect(24 + x * 10, 24 + y * 10, 10, 10, (x + y) % 2 == 0 ? Qt::white : Qt::black);

    p.setFont(QFont(QStringLiteral("Segoe UI"), 30, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(QRect(124, 18, 420, 90), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("ImageLab"));
    p.end();

    setDocument(bridge::fromQImage(canvas), tr("örnek"), QString());
    statusBar()->showMessage(tr("Örnek görüntü oluşturuldu."), 4000);
}

bool MainWindow::selectFilter(std::string_view stepText, QString* error) {
    try {
        const imglib::StepText step = imglib::parseStepText(stepText);
        const imglib::Filter& filter = imglib::FilterRegistry::instance().get(step.id);
        const imglib::Params params = filter.resolve(step.params); // hatalı ayar → istisna
        QTreeWidgetItem* item = itemFor(filter.id());
        if (item == nullptr) throw std::logic_error("filtre ağaçta yok: " + filter.id());
        search_->clear(); // arama yüzünden gizlenmiş olabilir
        tree_->setCurrentItem(item);
        params_->setParams(params);
        return true;
    } catch (const std::exception& e) {
        if (error != nullptr) *error = bridge::text(e.what());
        return false;
    }
}

bool MainWindow::applyStep(std::string_view stepText, QString* error) {
    return selectFilter(stepText, error) && applySelected(error);
}

void MainWindow::flushPreview() {
    if (previewTimer_->isActive()) computePreview();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (maybeDiscardChanges())
        event->accept();
    else
        event->ignore();
}

// ---------------------------------------------------------------- kullanıcı eylemleri

void MainWindow::openDialog() {
    if (!maybeDiscardChanges()) return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Görüntü aç"), lastDir_, tr(kImageFilter));
    if (path.isEmpty()) return;
    QString error;
    if (!openFile(path, &error)) QMessageBox::critical(this, tr("Açılamadı"), error);
}

void MainWindow::saveDialog() {
    if (current_.empty()) return;
    flushPreview();
    const imglib::Image& image = resultImage();

    const QString png = tr("PNG (*.png)");
    const QString jpeg = tr("JPEG (*.jpg *.jpeg)");
    const QString bmp = tr("BMP (*.bmp)");
    const QString pnm = tr("PPM / PGM (*.ppm *.pgm)");
    QString selected = png;
    QString path = QFileDialog::getSaveFileName(this, tr("Sonucu kaydet"), suggestedPath(QStringLiteral("_sonuc.png")),
                                                QStringList{png, jpeg, bmp, pnm}.join(QStringLiteral(";;")), &selected);
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) { // uzantı yazılmadıysa seçili türden al
        if (selected == jpeg)
            path += QStringLiteral(".jpg");
        else if (selected == bmp)
            path += QStringLiteral(".bmp");
        else if (selected == pnm)
            path += image.channels() >= 3 ? QStringLiteral(".ppm") : QStringLiteral(".pgm");
        else
            path += QStringLiteral(".png");
    }

    int quality = 92;
    try {
        if (imglib::formatFromExtension(bridge::toPath(path)) == imglib::FileFormat::JPEG) {
            bool ok = false;
            quality = QInputDialog::getInt(this, tr("JPEG kalitesi"),
                                           tr("Kalite (1–100). Yüksek değer: daha iyi görüntü, daha büyük dosya."), 92,
                                           1, 100, 1, &ok);
            if (!ok) return;
        }
    } catch (const std::exception& e) { // desteklenmeyen uzantı
        QMessageBox::critical(this, tr("Kaydedilemedi"), bridge::text(e.what()));
        return;
    }
    QString error;
    if (!saveResult(path, quality, &error)) QMessageBox::critical(this, tr("Kaydedilemedi"), error);
}

void MainWindow::saveRecipeDialog() {
    flushPreview();
    if (resultPipeline().empty()) {
        statusBar()->showMessage(tr("Kaydedilecek adım yok: önce bir filtre seçin ya da uygulayın."), 5000);
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Tarifi kaydet"), suggestedPath(QStringLiteral("_tarif.txt")),
                                                      tr(kRecipeFilter));
    if (path.isEmpty()) return;
    QString error;
    if (!saveRecipe(path, &error)) QMessageBox::critical(this, tr("Kaydedilemedi"), error);
}

void MainWindow::loadRecipeDialog() {
    if (current_.empty()) return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Tarif uygula"), lastDir_, tr(kRecipeFilter));
    if (path.isEmpty()) return;
    QString error;
    if (!applyRecipe(path, &error)) QMessageBox::critical(this, tr("Tarif uygulanamadı"), error);
}

bool MainWindow::saveResult(const QString& path, int jpegQuality, QString* error) {
    if (current_.empty()) {
        if (error != nullptr) *error = tr("Kaydedilecek görüntü yok.");
        return false;
    }
    flushPreview();
    try {
        const WaitCursor wait;
        imglib::save(resultImage(), bridge::toPath(path), jpegQuality);
    } catch (const std::exception& e) {
        if (error != nullptr) *error = bridge::text(e.what());
        return false;
    }
    lastDir_ = QFileInfo(path).absolutePath();
    modified_ = false;
    setWindowModified(false);
    statusBar()->showMessage(tr("Kaydedildi: %1").arg(QDir::toNativeSeparators(path)), 5000);
    return true;
}

bool MainWindow::saveRecipe(const QString& path, QString* error) {
    flushPreview();
    const imglib::Pipeline pipeline = resultPipeline();
    if (pipeline.empty()) {
        if (error != nullptr) *error = tr("Kaydedilecek adım yok: önce bir filtre seçin ya da uygulayın.");
        return false;
    }
    const std::string text = "# ImageLab tarifi (imglib " + std::string(imglib::version()) + ")\n" +
                             "# Komut satırında: imglib-cli girdi.png -o cikti.png --recipe \"" +
                             QFileInfo(path).fileName().toStdString() + "\"\n" + pipeline.toString();
    QFile file(path);
    const auto size = static_cast<qint64>(text.size());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(text.data(), size) != size) {
        if (error != nullptr)
            *error = tr("%1 yazılamadı: %2").arg(QDir::toNativeSeparators(path), file.errorString());
        return false;
    }
    lastDir_ = QFileInfo(path).absolutePath();
    statusBar()->showMessage(tr("Tarif kaydedildi (%n adım): %1", nullptr, static_cast<int>(pipeline.size()))
                                 .arg(QDir::toNativeSeparators(path)),
                             5000);
    return true;
}

bool MainWindow::applyRecipe(const QString& path, QString* error) {
    if (current_.empty()) {
        if (error != nullptr) *error = tr("Önce bir görüntü açın.");
        return false;
    }
    const QString name = QFileInfo(path).fileName();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr) *error = tr("%1 okunamadı: %2").arg(QDir::toNativeSeparators(path), file.errorString());
        return false;
    }
    const QByteArray bytes = file.readAll();
    try {
        const imglib::Pipeline pipeline =
            imglib::Pipeline::parse(std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size())));
        if (pipeline.empty()) throw std::invalid_argument("tarifte adım yok");
        imglib::PipelineResult result;
        {
            const WaitCursor wait;
            result = pipeline.run(current_);
        }
        double total = 0.0;
        for (const imglib::StepReport& step : result.steps) total += step.milliseconds;
        applied_.append(pipeline);
        modified_ = true;
        setWindowModified(true);
        lastDir_ = QFileInfo(path).absolutePath();
        setCurrent(std::move(result.image), true);
        statusBar()->showMessage(
            tr("Tarif uygulandı: %n adım, %1 ms", nullptr, static_cast<int>(pipeline.size())).arg(total, 0, 'f', 1),
            5000);
        return true;
    } catch (const std::exception& e) {
        if (error != nullptr) *error = name + QStringLiteral(": ") + bridge::text(e.what());
        return false;
    }
}

void MainWindow::applyCurrent() {
    if (current_.empty()) {
        statusBar()->showMessage(tr("Önce bir görüntü açın (Ctrl+O)."), 4000);
        return;
    }
    QString error;
    if (!applySelected(&error) && !error.isEmpty()) QMessageBox::warning(this, tr("Uygulanamadı"), error);
}

void MainWindow::revertToOriginal() {
    if (applied_.empty()) return;
    applied_.clear();
    modified_ = false;
    setWindowModified(false);
    setCurrent(original_, true);
    statusBar()->showMessage(tr("Orijinal görüntüye dönüldü."), 4000);
}

void MainWindow::showAbout() {
    QMessageBox::about(this, tr("ImageLab hakkında"),
                       tr("<h3>ImageLab %1</h3>"
                          "<p>C++20 ile yazılmış görüntü işleme kütüphanesi <b>imglib</b> ve Qt %2 arayüzü.</p>"
                          "<p>%3 filtre · PNG, JPEG, BMP, PPM / PGM</p>"
                          "<p>Komut satırı aracı: <code>imglib-cli --help</code></p>")
                           .arg(QString::fromUtf8(imglib::version()), QString::fromLatin1(qVersion()))
                           .arg(imglib::FilterRegistry::instance().size()));
}

void MainWindow::filterTree(const QString& text) {
    const QString needle = text.trimmed();
    for (int i = 0; i < tree_->topLevelItemCount(); ++i) {
        QTreeWidgetItem* group = tree_->topLevelItem(i);
        int visible = 0;
        for (int j = 0; j < group->childCount(); ++j) {
            QTreeWidgetItem* item = group->child(j);
            const bool match = needle.isEmpty() || item->text(0).contains(needle, Qt::CaseInsensitive) ||
                               item->data(0, Qt::UserRole).toString().contains(needle, Qt::CaseInsensitive) ||
                               item->toolTip(0).contains(needle, Qt::CaseInsensitive);
            item->setHidden(!match);
            if (match) ++visible;
        }
        group->setHidden(visible == 0);
        if (visible > 0) group->setExpanded(true);
    }
}

void MainWindow::onFilterChanged() {
    const imglib::Filter* filter = selectedFilter();
    params_->setFilter(filter);
    paramsBox_->setTitle(filter != nullptr ? bridge::text(filter->name()) : tr("Ayarlar"));
    description_->setText(filter != nullptr
                              ? bridge::text(filter->description())
                              : tr("Listeden bir filtre seçin. Ayarları değiştirdikçe sonuç sağda görünür; "
                                   "\"Uygula\" ile sonuç kalıcı olur ve sonraki filtre onun üzerine uygulanır."));
    clearPreview();
    if (filter != nullptr && live_->isChecked() && !current_.empty()) {
        computePreview(); // filtre değişince beklemeden hesapla
        return;
    }
    showPreview();
    updateUi();
}

void MainWindow::onParamsChanged() {
    if (live_->isChecked()) schedulePreview();
    updateUi();
}

// ---------------------------------------------------------------- işlem

const imglib::Filter* MainWindow::selectedFilter() const {
    const QTreeWidgetItem* item = tree_->currentItem();
    if (item == nullptr) return nullptr;
    const QString id = item->data(0, Qt::UserRole).toString();
    return id.isEmpty() ? nullptr : imglib::FilterRegistry::instance().find(id.toStdString());
}

QTreeWidgetItem* MainWindow::itemFor(std::string_view id) const {
    const QString wanted = QString::fromUtf8(id.data(), static_cast<qsizetype>(id.size()));
    for (QTreeWidgetItemIterator it(tree_); *it != nullptr; ++it)
        if ((*it)->data(0, Qt::UserRole).toString() == wanted) return *it;
    return nullptr;
}

void MainWindow::setDocument(imglib::Image image, const QString& name, const QString& path) {
    original_ = image;
    applied_.clear();
    modified_ = false;
    documentName_ = name;
    documentPath_ = path;
    setWindowTitle(tr("%1[*] — ImageLab").arg(name));
    setWindowModified(false);
    setCurrent(std::move(image), true);
}

void MainWindow::setCurrent(imglib::Image image, bool recomputePreview) {
    current_ = std::move(image);
    beforeView_->setImage(current_.empty() ? QImage() : bridge::toQImage(current_));
    clearPreview();
    if (recomputePreview && live_->isChecked() && selectedFilter() != nullptr && !current_.empty()) {
        computePreview();
        return;
    }
    showPreview();
    updateUi();
}

void MainWindow::schedulePreview() {
    if (selectedFilter() != nullptr && !current_.empty()) previewTimer_->start();
}

void MainWindow::computePreview() {
    const imglib::Filter* filter = selectedFilter();
    clearPreview();
    if (filter != nullptr && !current_.empty()) {
        previewFilter_ = filter;
        previewParams_ = params_->params();
        try {
            const auto start = std::chrono::steady_clock::now();
            imglib::FilterOutput out = filter->run(current_, previewParams_);
            previewMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            preview_ = std::move(out.image);
            previewMessage_ = bridge::text(out.message);
        } catch (const std::exception& e) {
            previewError_ = bridge::text(e.what());
        }
    }
    showPreview();
    updateUi();
}

void MainWindow::clearPreview() {
    previewTimer_->stop();
    preview_ = {};
    previewFilter_ = nullptr;
    previewParams_.clear();
    previewMs_ = 0.0;
    previewMessage_.clear();
    previewError_.clear();
}

bool MainWindow::applySelected(QString* error) {
    const imglib::Filter* filter = selectedFilter();
    if (filter == nullptr || current_.empty()) {
        if (error != nullptr) *error = current_.empty() ? tr("Önce bir görüntü açın.") : tr("Önce bir filtre seçin.");
        return false;
    }
    if (isPreviewStale()) computePreview(); // önizleme güncelse yeniden hesaplanmaz
    if (preview_.empty()) {
        if (error != nullptr) *error = previewError_;
        return false;
    }
    try {
        applied_.add(filter->id(), previewParams_);
    } catch (const std::exception& e) {
        if (error != nullptr) *error = bridge::text(e.what());
        return false;
    }
    modified_ = true;
    setWindowModified(true);
    const QString name = bridge::text(filter->name());
    imglib::Image result = std::move(preview_);
    // Sonuç yeni girdi olur. Önizleme hemen yeniden hesaplanmaz: aynı filtre ikinci kez uygulanmış
    // gibi görünmesin; ayar değişince ya da F5 ile hesaplanır.
    setCurrent(std::move(result), false);
    statusBar()->showMessage(tr("Uygulandı: %1").arg(name), 4000);
    return true;
}

bool MainWindow::isPreviewStale() const {
    const imglib::Filter* filter = selectedFilter();
    if (filter == nullptr || current_.empty()) return false;
    return previewFilter_ != filter || previewParams_ != params_->params();
}

const imglib::Image& MainWindow::resultImage() const {
    return preview_.empty() ? current_ : preview_;
}

imglib::Pipeline MainWindow::resultPipeline() const {
    imglib::Pipeline pipeline = applied_;
    if (!preview_.empty() && previewFilter_ != nullptr) pipeline.add(previewFilter_->id(), previewParams_);
    return pipeline;
}

bool MainWindow::maybeDiscardChanges() {
    if (!modified_) return true;
    QMessageBox box(QMessageBox::Question, tr("Kaydedilmemiş değişiklikler"),
                    tr("Uygulanan adımlar henüz kaydedilmedi. Önce kaydetmek ister misiniz?"), QMessageBox::NoButton,
                    this);
    QPushButton* save = box.addButton(tr("Kaydet"), QMessageBox::AcceptRole);
    QPushButton* discard = box.addButton(tr("Kaydetme"), QMessageBox::DestructiveRole);
    box.addButton(tr("Vazgeç"), QMessageBox::RejectRole);
    box.setDefaultButton(save);
    box.exec();
    if (box.clickedButton() == save) {
        saveDialog();
        return !modified_;
    }
    return box.clickedButton() == discard;
}

QString MainWindow::suggestedPath(const QString& suffix) const {
    const QString base = documentPath_.isEmpty() ? QStringLiteral("ornek") : QFileInfo(documentPath_).completeBaseName();
    return QDir(lastDir_).filePath(base + suffix);
}

// ---------------------------------------------------------------- görünüm

void MainWindow::showPreview() {
    if (!previewError_.isEmpty()) {
        afterView_->setPlaceholder(tr("Filtre uygulanamadı:\n\n%1").arg(previewError_));
        afterView_->setImage(QImage());
    } else if (!preview_.empty()) {
        afterView_->setImage(bridge::toQImage(preview_));
    } else {
        afterView_->setPlaceholder(tr("Filtre sonucu burada görünecek."));
        afterView_->setImage(beforeView_->image()); // örtük paylaşım: piksel kopyası yok
    }
}

void MainWindow::updateUi() {
    const imglib::Filter* filter = selectedFilter();
    const bool hasImage = !current_.empty();
    const bool stale = isPreviewStale();
    const int steps = static_cast<int>(applied_.size());

    beforeTitle_->setText(steps == 0 ? tr("Orijinal") : tr("Girdi — orijinal + %n adım", nullptr, steps));
    QString after = tr("Sonuç");
    if (filter != nullptr) {
        after += QStringLiteral(" — ") + bridge::text(filter->name());
        if (hasImage) {
            if (!previewError_.isEmpty())
                after += tr("  · hata");
            else if (previewFilter_ == nullptr)
                after += tr("  · önizlemek için F5");
            else if (stale)
                after += tr("  · güncel değil (F5)");
            else if (!previewMessage_.isEmpty())
                after += QStringLiteral("  · ") + previewMessage_; // ör. "320 × 213 piksel"
        }
    }
    afterTitle_->setText(after);

    // Durum çubuğu
    sizeLabel_->setText(!hasImage            ? tr("Görüntü yok")
                        : preview_.empty() ? describe(current_)
                                           : describe(current_) + QStringLiteral("  →  ") + describe(preview_));
    timeLabel_->setVisible(!preview_.empty());
    timeLabel_->setText(tr("%1 ms").arg(previewMs_, 0, 'f', previewMs_ < 10.0 ? 2 : 1));
    stepsLabel_->setText(tr("%n adım uygulandı", nullptr, steps));

    // Eylemler
    saveAct_->setEnabled(hasImage);
    loadRecipeAct_->setEnabled(hasImage);
    saveRecipeAct_->setEnabled(hasImage && (steps > 0 || !preview_.empty()));
    previewAct_->setEnabled(hasImage && filter != nullptr);
    applyAct_->setEnabled(hasImage && filter != nullptr);
    revertAct_->setEnabled(steps > 0);
    live_->setEnabled(filter != nullptr);
    defaultsButton_->setEnabled(filter != nullptr && !filter->params().empty());
    previewButton_->setVisible(!live_->isChecked()); // canlı önizlemede gereksiz
    previewButton_->setEnabled(previewAct_->isEnabled());
    applyButton_->setEnabled(applyAct_->isEnabled());
}
