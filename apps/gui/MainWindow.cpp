#include "MainWindow.hpp"

#include "Delegates.hpp"
#include "HistogramView.hpp"
#include "ImageView.hpp"
#include "ParamPanel.hpp"
#include "Previewer.hpp"
#include "QtBridge.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <imglib/FilterRegistry.hpp>
#include <imglib/io.hpp>
#include <imglib/version.hpp>

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadialGradient>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr const char* kImageFilter = "Görüntüler (*.png *.jpg *.jpeg *.bmp *.ppm *.pgm *.pnm);;Tüm dosyalar (*)";
constexpr const char* kRecipeFilter = "Tarif dosyası (*.txt);;Tüm dosyalar (*)";

// Ayar anahtarları (QSettings)
constexpr const char* kRecentKey = "recent";
constexpr const char* kCompareKey = "view/compare";
constexpr const char* kExpandedKey = "filters/expanded";
constexpr const char* kLastDirKey = "files/lastDir";
constexpr int kMaxRecent = 8;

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

QString formatMs(double ms) {
    return QObject::tr("%1 ms").arg(QLocale().toString(ms, 'f', ms < 10.0 ? 2 : 1));
}

// Zengin metinde ikincil (soluk, normal kalınlıkta) parça.
QString muted(const QString& text) {
    return QStringLiteral("<span style=\"color:%1; font-weight:400\">%2</span>")
        .arg(QColor::fromRgba(theme::kMuted).name(), text.toHtmlEscaped());
}

QString compareModeName(MainWindow::CompareMode mode) {
    switch (mode) {
    case MainWindow::CompareMode::Split: return QStringLiteral("split");
    case MainWindow::CompareMode::Side: return QStringLiteral("side");
    case MainWindow::CompareMode::Single: return QStringLiteral("single");
    }
    return QStringLiteral("split");
}

// Uzun işlemlerde kum saati imleci; istisna fırlasa da geri alınır.
class WaitCursor {
public:
    WaitCursor() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~WaitCursor() { QApplication::restoreOverrideCursor(); }
    WaitCursor(const WaitCursor&) = delete;
    WaitCursor& operator=(const WaitCursor&) = delete;
};

// Sürüklenen dosyanın türü: uzantıdan.
enum class DropKind { None, Image, Recipe };

DropKind dropKind(const QString& path) {
    if (path.isEmpty()) return DropKind::None;
    if (QFileInfo(path).suffix().compare(QLatin1String("txt"), Qt::CaseInsensitive) == 0) return DropKind::Recipe;
    try {
        (void)imglib::formatFromExtension(bridge::toPath(path));
        return DropKind::Image;
    } catch (const std::exception&) {
        return DropKind::None;
    }
}

QString firstLocalFile(const QList<QUrl>& urls) {
    for (const QUrl& url : urls)
        if (url.isLocalFile()) return url.toLocalFile();
    return {};
}

QLabel* makeLabel(const QString& text, const char* role = nullptr) {
    auto* label = new QLabel(text);
    if (role != nullptr) label->setProperty("role", role);
    return label;
}

QFrame* makeVLine() {
    auto* line = new QFrame;
    line->setProperty("role", "vline");
    line->setFixedSize(1, 20);
    return line;
}

QToolButton* makeToolButton(QAction* action, Qt::ToolButtonStyle style, const char* variant = nullptr) {
    auto* button = new QToolButton;
    button->setDefaultAction(action);
    button->setToolButtonStyle(style);
    button->setIconSize(QSize(16, 16));
    if (variant != nullptr) button->setProperty("variant", variant);
    return button;
}

// Denetçi kartı: yuvarlak köşeli, kenarlı yüzey.
QFrame* makeCard(QVBoxLayout*& layout) {
    auto* card = new QFrame;
    card->setObjectName(QStringLiteral("card"));
    layout = new QVBoxLayout(card);
    layout->setContentsMargins(12, 12, 12, 12);
    return card;
}

void setRole(QWidget* widget, const char* role) {
    if (widget->property("role").toString() == QLatin1String(role)) return;
    widget->setProperty("role", role);
    theme::repolish(widget);
}

// Geçmiş listesi: içeriği kadar değil, kartın kalan yerini dolduracak kadar yer ister.
class HistoryList final : public QListWidget {
public:
    using QListWidget::QListWidget;
    [[nodiscard]] QSize sizeHint() const override { return {240, 2 * HistoryItemDelegate::kRowHeight + 4}; }
};

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    imglib::registerBuiltinFilters(); // tekrar çağırmak zararsız
    {
        const QSettings settings;
        lastDir_ = settings.value(kLastDirKey, QStandardPaths::writableLocation(QStandardPaths::PicturesLocation))
                       .toString();
        compareMode_ = compareModeFromName(settings.value(kCompareKey).toString()).value_or(CompareMode::Split);
    }

    previewer_ = new Previewer(this);
    connect(previewer_, &Previewer::finished, this, &MainWindow::onPreviewFinished);
    connect(previewer_, &Previewer::busyChanged, this, &MainWindow::onBusyChanged);

    previewTimer_ = new QTimer(this);
    previewTimer_->setSingleShot(true);
    previewTimer_->setInterval(40); // kaydırıcı sürüklenirken art arda gelen değişiklikleri birleştir
    connect(previewTimer_, &QTimer::timeout, this, &MainWindow::requestPreview);

    revealTimer_ = new QTimer(this);
    revealTimer_->setSingleShot(true);
    revealTimer_->setInterval(150);
    connect(revealTimer_, &QTimer::timeout, this, [this] {
        // Yeni filtrenin sonucu gecikiyor: eski filtrenin sonucu yanıltmasın, girdiyi göster.
        if (previewFilter_ != nullptr && previewFilter_ != selectedFilter()) {
            clearPreview();
            showPreview();
            updateUi();
        }
    });

    busyTimer_ = new QTimer(this);
    busyTimer_->setSingleShot(true);
    busyTimer_->setInterval(200);
    connect(busyTimer_, &QTimer::timeout, this, [this] {
        busyShown_ = isPreviewBusy();
        updateUi();
    });

    createActions();
    createHeader();
    createFilterPanel();
    createCanvas();
    createInspector();
    createMenus();
    createStatusBar();
    populateFilterTree();
    setAcceptDrops(true); // görüntü ya da tarif dosyası pencereye bırakılabilir

    setWindowTitle(QStringLiteral("ImageLab"));
    const QSize available = screen() != nullptr ? screen()->availableSize() : QSize(1440, 900);
    resize(QSize(1440, 880).boundedTo(available * 0.92));
    resizeDocks({dock_, inspectorDock_}, {264, 320}, Qt::Horizontal);
    refreshRecent();
    onFilterChanged(); // boş ayar kartı
    refreshHistoryList();
    refreshViews();
    updateUi();
}

MainWindow::~MainWindow() {
    delete previewer_; // önce arka plandaki iş beklenir, sonra pencerenin geri kalanı yıkılır
    previewer_ = nullptr;
}

std::optional<MainWindow::CompareMode> MainWindow::compareModeFromName(const QString& name) {
    for (CompareMode mode : {CompareMode::Split, CompareMode::Side, CompareMode::Single})
        if (name.compare(compareModeName(mode), Qt::CaseInsensitive) == 0) return mode;
    return std::nullopt;
}

// ---------------------------------------------------------------- kurulum

void MainWindow::createActions() {
    using theme::Icon;

    openAct_ = new QAction(theme::icon(Icon::Open), tr("&Aç…"), this);
    openAct_->setIconText(tr("Aç"));
    openAct_->setShortcut(QKeySequence::Open);
    openAct_->setToolTip(tr("Görüntü aç (Ctrl+O)"));
    openAct_->setStatusTip(tr("Bir görüntü dosyası aç (pencereye sürükleyip bırakmak da olur)"));
    connect(openAct_, &QAction::triggered, this, &MainWindow::openDialog);

    sampleAct_ = new QAction(tr("Ö&rnek görüntü"), this);
    sampleAct_->setStatusTip(tr("Filtreleri denemek için yapay bir örnek görüntü oluştur"));
    connect(sampleAct_, &QAction::triggered, this, [this] {
        if (maybeDiscardChanges()) openSample();
    });

    samplesAct_ = new QAction(tr("Örnek &görüntüler…"), this);
    samplesAct_->setObjectName(QStringLiteral("samplesAction"));
    samplesAct_->setStatusTip(tr("samples klasöründeki deneme görüntülerinden birini aç"));
    samplesAct_->setEnabled(!samplesFolder().isEmpty());
    connect(samplesAct_, &QAction::triggered, this, &MainWindow::openSamplesDialog);

    saveAct_ = new QAction(theme::icon(Icon::Save, theme::kWhite), tr("&Kaydet…"), this);
    saveAct_->setIconText(tr("Kaydet"));
    saveAct_->setShortcut(QKeySequence::Save);
    saveAct_->setToolTip(tr("Sonucu kaydet (Ctrl+S)"));
    saveAct_->setStatusTip(tr("Görünen sonucu dosyaya kaydet"));
    connect(saveAct_, &QAction::triggered, this, &MainWindow::saveDialog);

    loadRecipeAct_ = new QAction(theme::icon(Icon::RecipeLoad, 0xffc8c8c8), tr("Tarif &uygula…"), this);
    loadRecipeAct_->setToolTip(tr("Tarif uygula: bir tarif dosyasındaki adımları geçerli görüntüye uygula"));
    connect(loadRecipeAct_, &QAction::triggered, this, &MainWindow::loadRecipeDialog);

    saveRecipeAct_ = new QAction(theme::icon(Icon::RecipeSave, 0xffc8c8c8), tr("&Tarifi kaydet…"), this);
    saveRecipeAct_->setToolTip(tr("Tarif olarak kaydet: sonucu üreten adımlar, komut satırı da okur"));
    connect(saveRecipeAct_, &QAction::triggered, this, &MainWindow::saveRecipeDialog);

    quitAct_ = new QAction(tr("&Çıkış"), this);
    quitAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    connect(quitAct_, &QAction::triggered, this, &QWidget::close);

    undoAct_ = new QAction(theme::icon(Icon::Undo), tr("&Geri al"), this);
    undoAct_->setIconText(tr("Geri al"));
    undoAct_->setShortcuts(QKeySequence::Undo);
    undoAct_->setStatusTip(tr("Son adımı geri al (silinmez: İleri al ile geri gelir)"));
    connect(undoAct_, &QAction::triggered, this, [this] { undo(); });

    redoAct_ = new QAction(theme::icon(Icon::Redo), tr("İ&leri al"), this);
    redoAct_->setIconText(tr("İleri al"));
    redoAct_->setShortcuts(QKeySequence::Redo);
    redoAct_->setStatusTip(tr("Geri alınan adımı yeniden uygula"));
    connect(redoAct_, &QAction::triggered, this, [this] { redo(); });

    previewAct_ = new QAction(tr("Ö&nizle"), this);
    previewAct_->setShortcut(QKeySequence(Qt::Key_F5));
    previewAct_->setStatusTip(tr("Seçili filtrenin sonucunu hesapla"));
    connect(previewAct_, &QAction::triggered, this, &MainWindow::requestPreview);

    applyAct_ = new QAction(theme::icon(Icon::Check), tr("&Uygula"), this);
    applyAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    applyAct_->setStatusTip(tr("Sonucu kalıcı yap: sonraki filtre bu görüntüye uygulanır"));
    connect(applyAct_, &QAction::triggered, this, &MainWindow::applyCurrent);

    revertAct_ = new QAction(tr("&Orijinale dön"), this);
    revertAct_->setToolTip(tr("Orijinal görüntüye dön (adımlar silinmez: İleri al ile geri gelir)"));
    connect(revertAct_, &QAction::triggered, this, &MainWindow::revertToOriginal);

    findAct_ = new QAction(tr("&Filtre ara"), this);
    findAct_->setShortcut(QKeySequence::Find);
    connect(findAct_, &QAction::triggered, this, [this] {
        dock_->show();
        search_->setFocus(Qt::ShortcutFocusReason);
        search_->selectAll();
    });

    // Karşılaştırma: tek harfli kısayollar (yazı kutularında yazarken tetiklenmez)
    compareGroup_ = new QActionGroup(this);
    compareGroup_->setExclusive(true);
    const auto modeAction = [this](Icon icon, const QString& text, const QString& iconText, Qt::Key key,
                                   const QString& tip) {
        auto* act = new QAction(theme::icon(icon, theme::kMuted, theme::kWhite), text, this);
        act->setIconText(iconText);
        act->setShortcut(QKeySequence(key));
        act->setToolTip(tip);
        act->setCheckable(true);
        compareGroup_->addAction(act);
        return act;
    };
    splitAct_ = modeAction(Icon::Split, tr("&Bölünmüş"), tr("Bölünmüş"), Qt::Key_B,
                           tr("Bölünmüş: çizginin solunda girdi, sağında sonuç (B)"));
    sideAct_ = modeAction(Icon::Side, tr("&Yan yana"), tr("Yan yana"), Qt::Key_Y, tr("Yan yana: girdi ve sonuç ayrı (Y)"));
    singleAct_ = modeAction(Icon::Single, tr("&Tek (yalnız sonuç)"), tr("Tek"), Qt::Key_T,
                            tr("Tek: yalnız sonuç; girdiyi görmek için düğmeyi basılı tutun (T)"));
    connect(compareGroup_, &QActionGroup::triggered, this, [this](QAction* act) {
        const CompareMode mode = act == splitAct_ ? CompareMode::Split
                                 : act == sideAct_ ? CompareMode::Side
                                                   : CompareMode::Single;
        QSettings().setValue(kCompareKey, compareModeName(mode));
        setCompareMode(mode);
    });

    // Yakınlaştırma: görünümler birbirine bağlı, biri değişince ötekiler de değişir.
    zoomInAct_ = new QAction(theme::icon(Icon::ZoomIn), tr("Ya&kınlaştır"), this);
    zoomInAct_->setShortcuts(QKeySequence::ZoomIn);
    zoomInAct_->setToolTip(tr("Yakınlaştır (Ctrl +)"));
    connect(zoomInAct_, &QAction::triggered, this, [this] { activeView()->zoomIn(); });
    zoomOutAct_ = new QAction(theme::icon(Icon::ZoomOut), tr("&Uzaklaştır"), this);
    zoomOutAct_->setShortcuts(QKeySequence::ZoomOut);
    zoomOutAct_->setToolTip(tr("Uzaklaştır (Ctrl −)"));
    connect(zoomOutAct_, &QAction::triggered, this, [this] { activeView()->zoomOut(); });
    fitAct_ = new QAction(theme::icon(Icon::Fit), tr("Pencereye &sığdır"), this);
    fitAct_->setIconText(tr("Sığdır"));
    fitAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    fitAct_->setToolTip(tr("Pencereye sığdır (Ctrl+0)"));
    connect(fitAct_, &QAction::triggered, this, [this] { activeView()->fitToWindow(); });
    actualSizeAct_ = new QAction(tr("Gerçek boyut (%&100)"), this);
    actualSizeAct_->setIconText(QStringLiteral("1:1"));
    actualSizeAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_1));
    actualSizeAct_->setToolTip(tr("Gerçek boyut (Ctrl+1)"));
    connect(actualSizeAct_, &QAction::triggered, this, [this] { activeView()->actualSize(); });

    fullScreenAct_ = new QAction(tr("Tam &ekran"), this);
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

    // Nesne adları: arayüz testleri bileşenleri bu adlarla bulur.
    openAct_->setObjectName(QStringLiteral("openAction"));
    sampleAct_->setObjectName(QStringLiteral("sampleAction"));
    saveAct_->setObjectName(QStringLiteral("saveAction"));
    loadRecipeAct_->setObjectName(QStringLiteral("loadRecipeAction"));
    saveRecipeAct_->setObjectName(QStringLiteral("saveRecipeAction"));
    undoAct_->setObjectName(QStringLiteral("undoAction"));
    redoAct_->setObjectName(QStringLiteral("redoAction"));
    previewAct_->setObjectName(QStringLiteral("previewAction"));
    applyAct_->setObjectName(QStringLiteral("applyAction"));
    revertAct_->setObjectName(QStringLiteral("revertAction"));
    splitAct_->setObjectName(QStringLiteral("splitModeAction"));
    sideAct_->setObjectName(QStringLiteral("sideModeAction"));
    singleAct_->setObjectName(QStringLiteral("singleModeAction"));
    zoomInAct_->setObjectName(QStringLiteral("zoomInAction"));
    zoomOutAct_->setObjectName(QStringLiteral("zoomOutAction"));
    fitAct_->setObjectName(QStringLiteral("fitAction"));
    actualSizeAct_->setObjectName(QStringLiteral("actualSizeAction"));
}

void MainWindow::createHeader() {
    auto* header = new QWidget;
    header->setObjectName(QStringLiteral("header"));
    header->setFixedHeight(52);
    auto* h = new QHBoxLayout(header);
    h->setContentsMargins(12, 0, 12, 1); // altta 1 px kenar çizgisi
    h->setSpacing(8);

    auto* logo = new QLabel;
    logo->setPixmap(theme::logo(24, qApp->devicePixelRatio()));
    logo->setFixedSize(24, 24);
    auto* name = makeLabel(QStringLiteral("ImageLab"), "appName");
    // QMainWindow::menuBar() hiç çağrılmaz: çağrılırsa bu başlık çubuğunun yerine yeni bir menü çubuğu kurar.
    menuBar_ = new QMenuBar;
    menuBar_->setNativeMenuBar(false);
    menuBar_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    docName_ = makeLabel({}, "docName");
    docInfo_ = makeLabel({}, "muted");

    h->addWidget(logo);
    h->addWidget(name);
    h->addSpacing(6);
    h->addWidget(menuBar_);
    h->addWidget(makeVLine());
    h->addSpacing(2);
    h->addWidget(docName_);
    h->addWidget(docInfo_);
    h->addStretch(1);
    h->addWidget(makeToolButton(undoAct_, Qt::ToolButtonTextBesideIcon));
    h->addWidget(makeToolButton(redoAct_, Qt::ToolButtonTextBesideIcon));
    h->addWidget(makeVLine());
    h->addWidget(makeToolButton(openAct_, Qt::ToolButtonTextBesideIcon, "outline"));
    h->addWidget(makeToolButton(saveAct_, Qt::ToolButtonTextBesideIcon, "primary"));
    setMenuWidget(header);
}

void MainWindow::createFilterPanel() {
    auto* panel = new QWidget;
    panel->setObjectName(QStringLiteral("sidePanel"));
    panel->setMinimumWidth(220);
    auto* v = new QVBoxLayout(panel);
    v->setContentsMargins(12, 12, 12, 12);
    v->setSpacing(10);

    search_ = new QLineEdit;
    search_->setObjectName(QStringLiteral("filterSearch"));
    search_->setPlaceholderText(tr("Filtre ara"));
    search_->setClearButtonEnabled(true);
    search_->addAction(theme::icon(theme::Icon::Search, theme::kFaint, theme::kFaint), QLineEdit::LeadingPosition);
    search_->setMinimumHeight(36);
    searchHint_ = makeLabel(tr("Ctrl F"), "kbdHint");
    searchHint_->setParent(search_);
    searchHint_->setAttribute(Qt::WA_TransparentForMouseEvents);
    search_->installEventFilter(this); // ipucu sağ kenarda kalsın

    tree_ = new QTreeWidget;
    tree_->setObjectName(QStringLiteral("filterTree"));
    tree_->setHeaderHidden(true);
    tree_->setIndentation(0);
    tree_->setRootIsDecorated(false);
    tree_->setUniformRowHeights(true);
    tree_->setExpandsOnDoubleClick(false);
    tree_->setAnimated(false);
    tree_->setFrameShape(QFrame::NoFrame);
    tree_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tree_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree_->setItemDelegate(new FilterItemDelegate(tree_));
    tree_->setMouseTracking(true);
    tree_->viewport()->setAttribute(Qt::WA_Hover);
    tree_->viewport()->installEventFilter(this); // kategoriye tıklayınca aç / kapa; seçim değişmez

    filterFooter_ = makeLabel({}, "faint");
    filterFooter_->setWordWrap(true);
    filterFooter_->setContentsMargins(8, 0, 8, 0);

    v->addWidget(search_);
    v->addWidget(tree_, 1);
    v->addWidget(filterFooter_);

    dock_ = new QDockWidget(tr("Filtreler"), this);
    dock_->setObjectName(QStringLiteral("filtersDock"));
    dock_->setTitleBarWidget(new QWidget(dock_)); // başlıksız: panel pencerenin parçası gibi
    dock_->setFeatures(QDockWidget::DockWidgetClosable);
    dock_->setAllowedAreas(Qt::LeftDockWidgetArea);
    dock_->setWidget(panel);
    addDockWidget(Qt::LeftDockWidgetArea, dock_);

    connect(search_, &QLineEdit::textChanged, this, [this](const QString& text) {
        searchHint_->setVisible(text.isEmpty());
        filterTree(text);
    });
    connect(tree_, &QTreeWidget::currentItemChanged, this, &MainWindow::onFilterChanged);
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        if (!item->data(0, Qt::UserRole).toString().isEmpty()) applyCurrent(); // filtreye çift tık = uygula
    });
}

void MainWindow::createCanvas() {
    canvas_ = new QWidget;
    canvas_->setObjectName(QStringLiteral("canvas"));
    auto* v = new QVBoxLayout(canvas_);
    v->setContentsMargins(0, 0, 0, 0);
    stack_ = new QStackedWidget;
    stack_->setObjectName(QStringLiteral("canvasStack"));
    v->addWidget(stack_);

    // 0: karşılama ekranı
    emptyState_ = new EmptyState;
    emptyState_->setObjectName(QStringLiteral("emptyState"));
    auto* emptyScroll = new QScrollArea;
    emptyScroll->setWidget(emptyState_);
    emptyScroll->setWidgetResizable(true);
    emptyScroll->setFrameShape(QFrame::NoFrame);
    stack_->addWidget(emptyScroll);

    // 1: bölünmüş ve tek (altta yüzen çubuğa yer bırakarak sığdırır)
    compareView_ = new ImageView;
    compareView_->setObjectName(QStringLiteral("compareView"));
    compareView_->setFitMargins(QMargins(24, 24, 24, 84));
    stack_->addWidget(compareView_);

    // 2: yan yana
    auto* side = new QWidget;
    side->setObjectName(QStringLiteral("sidePage"));
    auto* grid = new QGridLayout(side);
    grid->setContentsMargins(16, 14, 16, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    beforeTitle_ = new CaptionLabel;
    afterTitle_ = new CaptionLabel;
    beforeTitle_->setObjectName(QStringLiteral("beforeTitle"));
    afterTitle_->setObjectName(QStringLiteral("afterTitle"));
    beforeTitle_->setParts(tr("Orijinal"));
    afterTitle_->setParts(tr("Sonuç"));
    beforeView_ = new ImageView;
    afterView_ = new ImageView;
    beforeView_->setObjectName(QStringLiteral("beforeView"));
    afterView_->setObjectName(QStringLiteral("afterView"));
    for (ImageView* view : {beforeView_, afterView_}) view->setFitMargins(QMargins(0, 0, 0, 76));
    grid->addWidget(beforeTitle_, 0, 0);
    grid->addWidget(afterTitle_, 0, 1);
    grid->addWidget(beforeView_, 1, 0);
    grid->addWidget(afterView_, 1, 1);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(1, 1);
    stack_->addWidget(side);
    setCentralWidget(canvas_);

    // Tuvalin üstünde yüzenler: meşgul çubuğu, durum etiketi, hata bandı, araç çubuğu, "girdi" düğmesi.
    busyBar_ = new BusyBar(canvas_);
    busyBar_->setToolTip(tr("Önizleme arka planda hesaplanıyor; pencereyi kullanmaya devam edebilirsiniz"));

    statusChip_ = new QFrame(canvas_);
    statusChip_->setObjectName(QStringLiteral("statusChip"));
    auto* chip = new QHBoxLayout(statusChip_);
    chip->setContentsMargins(10, 4, 8, 4);
    chip->setSpacing(8);
    statusText_ = new QLabel;
    statusKey_ = makeLabel(QStringLiteral("F5"), "kbd");
    chip->addWidget(statusText_);
    chip->addWidget(statusKey_);
    statusChip_->hide();

    errorBanner_ = new QFrame(canvas_);
    errorBanner_->setObjectName(QStringLiteral("errorBanner"));
    auto* banner = new QHBoxLayout(errorBanner_);
    banner->setContentsMargins(12, 10, 12, 10);
    banner->setSpacing(10);
    auto* warning = new QLabel;
    warning->setPixmap(theme::icon(theme::Icon::Warning, theme::kError).pixmap(QSize(18, 18), qApp->devicePixelRatio()));
    auto* texts = new QVBoxLayout;
    texts->setSpacing(2);
    texts->addWidget(makeLabel(tr("Önizleme hesaplanamadı"), "title"));
    errorText_ = new QLabel;
    errorText_->setObjectName(QStringLiteral("errorText"));
    errorText_->setWordWrap(true);
    texts->addWidget(errorText_);
    banner->addWidget(warning, 0, Qt::AlignTop);
    banner->addLayout(texts, 1);
    errorBanner_->hide();

    floatingBar_ = new QFrame(canvas_);
    floatingBar_->setObjectName(QStringLiteral("floatingBar"));
    auto* bar = new QHBoxLayout(floatingBar_);
    bar->setContentsMargins(4, 4, 4, 4);
    bar->setSpacing(4);
    auto* segmented = new QFrame;
    segmented->setObjectName(QStringLiteral("segmented"));
    auto* modes = new QHBoxLayout(segmented);
    modes->setContentsMargins(2, 2, 2, 2);
    modes->setSpacing(2);
    for (QAction* act : {splitAct_, sideAct_, singleAct_}) {
        QToolButton* button = makeToolButton(act, Qt::ToolButtonTextBesideIcon);
        modes->addWidget(button);
        modeButtons_ << button;
    }
    zoomLabel_ = makeLabel(QStringLiteral("%100"), "zoom");
    zoomLabel_->setObjectName(QStringLiteral("zoomLabel"));
    zoomLabel_->setMinimumWidth(46);
    zoomLabel_->setAlignment(Qt::AlignCenter);
    fitButton_ = makeToolButton(fitAct_, Qt::ToolButtonTextBesideIcon);
    bar->addWidget(segmented);
    bar->addWidget(makeVLine());
    bar->addWidget(makeToolButton(zoomOutAct_, Qt::ToolButtonIconOnly));
    bar->addWidget(zoomLabel_);
    bar->addWidget(makeToolButton(zoomInAct_, Qt::ToolButtonIconOnly));
    bar->addWidget(makeVLine());
    bar->addWidget(fitButton_);
    bar->addWidget(makeToolButton(actualSizeAct_, Qt::ToolButtonTextOnly));
    floatingBar_->hide();

    peekButton_ = new QToolButton(canvas_);
    peekButton_->setObjectName(QStringLiteral("peekButton"));
    peekButton_->setProperty("variant", "chip");
    peekButton_->setText(tr("Girdiyi göstermek için basılı tut"));
    peekButton_->hide();
    // Basılıyken düğmenin boyu değişmez: daralsaydı imleç dışında kalır, düğme "bırakıldı" sayılırdı.
    connect(peekButton_, &QToolButton::pressed, this, [this] {
        compareView_->setDisplay(ImageView::Display::Image);
        peekButton_->setText(tr("Girdi gösteriliyor"));
    });
    connect(peekButton_, &QToolButton::released, this, [this] {
        compareView_->setDisplay(ImageView::Display::Compare);
        peekButton_->setText(tr("Girdiyi göstermek için basılı tut"));
        layoutOverlays();
    });
    canvas_->installEventFilter(this); // boyut değişince yüzenleri yerleştir

    // Görünümler aynı yere aynı ölçekte bakar; imlecin altındaki piksel durum çubuğunda.
    const std::array<ImageView*, 3> views{compareView_, beforeView_, afterView_};
    for (ImageView* view : views) {
        for (ImageView* other : views)
            if (other != view) connect(view, &ImageView::viewChanged, other, &ImageView::setView);
        connect(view, &ImageView::hovered, this, &MainWindow::showPixel);
        connect(view, &ImageView::zoomLevelChanged, this, &MainWindow::updateZoomLabel);
    }
    connect(compareView_, &ImageView::splitChanged, this, [this] { updateUi(); });

    connect(emptyState_, &EmptyState::openRequested, this, &MainWindow::openDialog);
    connect(emptyState_, &EmptyState::sampleRequested, this, [this] {
        if (maybeDiscardChanges()) openSample();
    });
    connect(emptyState_, &EmptyState::samplesFolderRequested, this, &MainWindow::openSamplesDialog);
    emptyState_->setSamplesAvailable(samplesAct_->isEnabled());
    // Sıraya alınır: satır, tıklama olayı bitmeden yeniden kurulmasın.
    connect(emptyState_, &EmptyState::recentRequested, this, &MainWindow::openRecent, Qt::QueuedConnection);
    connect(emptyState_, &EmptyState::clearRecentRequested, this, [this] {
        QSettings().remove(kRecentKey);
        refreshRecent();
    });
}

void MainWindow::createInspector() {
    auto* body = new QWidget;
    body->setObjectName(QStringLiteral("inspectorBody"));
    auto* v = new QVBoxLayout(body);
    v->setContentsMargins(12, 12, 12, 12);
    v->setSpacing(10);
    v->addWidget(createHistogramCard());
    v->addWidget(createSettingsCard());
    v->addWidget(createHistoryCard(), 1);

    auto* scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("inspectorScroll"));
    scroll->setWidget(body);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMinimumWidth(300);

    inspectorDock_ = new QDockWidget(tr("Denetçi"), this);
    inspectorDock_->setObjectName(QStringLiteral("inspectorDock"));
    inspectorDock_->setTitleBarWidget(new QWidget(inspectorDock_));
    inspectorDock_->setFeatures(QDockWidget::DockWidgetClosable);
    inspectorDock_->setAllowedAreas(Qt::RightDockWidgetArea);
    inspectorDock_->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea, inspectorDock_);
}

QWidget* MainWindow::createHistogramCard() {
    QVBoxLayout* v = nullptr;
    QFrame* card = makeCard(v);
    v->setSpacing(10);

    auto* head = new QHBoxLayout;
    head->setSpacing(6);
    head->addWidget(makeLabel(tr("Histogram"), "cardTitle"));
    head->addStretch(1);
    auto* segmented = new QFrame;
    segmented->setObjectName(QStringLiteral("segmented"));
    segmented->setProperty("size", "small");
    auto* kinds = new QHBoxLayout(segmented);
    kinds->setContentsMargins(2, 2, 2, 2);
    kinds->setSpacing(2);
    lumaButton_ = new QToolButton;
    lumaButton_->setText(tr("Parlaklık"));
    lumaButton_->setToolTip(tr("Parlaklık: sonuç dolu, girdi çizgi olarak üst üste"));
    rgbButton_ = new QToolButton;
    rgbButton_->setText(QStringLiteral("RGB"));
    rgbButton_->setToolTip(tr("Sonucun kırmızı, yeşil ve mavi kanalları"));
    for (QToolButton* button : {lumaButton_, rgbButton_}) {
        button->setCheckable(true);
        button->setAutoExclusive(true);
        kinds->addWidget(button);
    }
    lumaButton_->setChecked(true);
    logButton_ = new QToolButton;
    logButton_->setText(QStringLiteral("log"));
    logButton_->setCheckable(true);
    logButton_->setProperty("variant", "toggle");
    logButton_->setToolTip(tr("Logaritmik ölçek: seyrek tonlar da görünür, tepeler kırpılmaz"));
    head->addWidget(segmented);
    head->addWidget(logButton_);

    histogram_ = new HistogramView;
    histogramStats_ = new QLabel;
    histogramStats_->setTextFormat(Qt::RichText);
    v->addLayout(head);
    v->addWidget(histogram_);
    v->addWidget(histogramStats_);

    histogram_->setObjectName(QStringLiteral("histogramView"));
    histogramStats_->setObjectName(QStringLiteral("histogramStats"));
    lumaButton_->setObjectName(QStringLiteral("histogramLuma"));
    rgbButton_->setObjectName(QStringLiteral("histogramRgb"));
    logButton_->setObjectName(QStringLiteral("histogramLog"));
    connect(lumaButton_, &QToolButton::toggled, this, [this](bool on) {
        if (on) histogram_->setMode(HistogramView::Mode::Luma);
    });
    connect(rgbButton_, &QToolButton::toggled, this, [this](bool on) {
        if (on) histogram_->setMode(HistogramView::Mode::Rgb);
    });
    connect(logButton_, &QToolButton::toggled, histogram_, &HistogramView::setLogScale);
    return card;
}

QWidget* MainWindow::createSettingsCard() {
    QVBoxLayout* v = nullptr;
    QFrame* card = makeCard(v);
    v->setSpacing(12);

    auto* titleRow = new QHBoxLayout;
    titleRow->setSpacing(8);
    filterTitle_ = makeLabel(tr("Ayarlar"), "cardTitle");
    filterTitle_->setObjectName(QStringLiteral("filterTitle"));
    filterTitle_->setWordWrap(true);
    categoryChip_ = makeLabel({}, "chip");
    categoryChip_->hide();
    titleRow->addWidget(filterTitle_, 1);
    titleRow->addWidget(categoryChip_, 0, Qt::AlignTop);
    description_ = makeLabel({}, "muted");
    description_->setObjectName(QStringLiteral("filterDescription"));
    description_->setWordWrap(true);
    auto* heading = new QVBoxLayout;
    heading->setSpacing(4);
    heading->addLayout(titleRow);
    heading->addWidget(description_);

    params_ = new ParamPanel;
    resultNote_ = makeLabel({}, "muted");
    resultNote_->setObjectName(QStringLiteral("resultNote"));
    resultNote_->setWordWrap(true);
    resultNote_->hide();

    liveRow_ = new QWidget;
    auto* liveLayout = new QHBoxLayout(liveRow_);
    liveLayout->setContentsMargins(0, 0, 0, 0);
    liveLayout->setSpacing(10);
    live_ = new Switch(tr("Canlı önizleme"));
    live_->setChecked(true);
    live_->setToolTip(tr("Ayar değiştikçe sonucu arka planda hesapla"));
    liveHint_ = makeLabel({}, "muted");
    liveLayout->addWidget(live_);
    liveLayout->addStretch(1);
    liveLayout->addWidget(liveHint_);

    settingsButtons_ = new QWidget;
    auto* buttons = new QHBoxLayout(settingsButtons_);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(8);
    defaultsButton_ = new QPushButton(tr("Varsayılanlar"));
    defaultsButton_->setToolTip(tr("Ayarları varsayılan değerlerine döndür"));
    previewButton_ = new QPushButton(tr("Önizle"));
    previewButton_->setToolTip(tr("Sonucu hesapla (F5)"));
    applyButton_ = new QPushButton(theme::icon(theme::Icon::Check, theme::kWhite, theme::kWhite), tr("Uygula"));
    applyButton_->setProperty("variant", "primary");
    applyButton_->setToolTip(tr("Sonucu kalıcı yap (Ctrl+Enter)"));
    for (QPushButton* button : {defaultsButton_, previewButton_, applyButton_}) {
        button->setFocusPolicy(Qt::TabFocus); // fareyle basınca odak çerçevesi kalmasın
        button->setMinimumHeight(34);
    }
    buttons->addWidget(defaultsButton_);
    buttons->addWidget(previewButton_);
    buttons->addWidget(applyButton_, 1);

    v->addLayout(heading);
    v->addWidget(params_);
    v->addWidget(resultNote_);
    v->addWidget(liveRow_);
    v->addWidget(settingsButtons_);

    params_->setObjectName(QStringLiteral("paramPanel"));
    live_->setObjectName(QStringLiteral("livePreview"));
    defaultsButton_->setObjectName(QStringLiteral("defaultsButton"));
    previewButton_->setObjectName(QStringLiteral("previewButton"));
    applyButton_->setObjectName(QStringLiteral("applyButton"));

    connect(params_, &ParamPanel::paramsChanged, this, &MainWindow::onParamsChanged);
    connect(live_, &QCheckBox::toggled, this, [this](bool on) {
        if (on)
            requestPreview();
        else
            previewTimer_->stop();
        updateUi();
    });
    connect(defaultsButton_, &QPushButton::clicked, params_, &ParamPanel::resetToDefaults);
    connect(previewButton_, &QPushButton::clicked, this, &MainWindow::requestPreview);
    connect(applyButton_, &QPushButton::clicked, this, &MainWindow::applyCurrent);
    return card;
}

QWidget* MainWindow::createHistoryCard() {
    QVBoxLayout* v = nullptr;
    QFrame* card = makeCard(v);
    v->setSpacing(8);

    auto* head = new QHBoxLayout;
    head->setSpacing(6);
    head->addWidget(makeLabel(tr("Geçmiş"), "cardTitle"));
    stepsChip_ = makeLabel({}, "muted");
    head->addWidget(stepsChip_);
    head->addStretch(1);
    head->addWidget(makeToolButton(loadRecipeAct_, Qt::ToolButtonIconOnly, "icon"));
    head->addWidget(makeToolButton(saveRecipeAct_, Qt::ToolButtonIconOnly, "icon"));

    historyEmpty_ = makeLabel(tr("Uyguladığınız her adım burada sıralanır. Bir adıma tıklayınca o ana dönersiniz; "
                                 "liste tarif olarak kaydedilebilir."),
                              "muted");
    historyEmpty_->setWordWrap(true);
    historyEmpty_->setAlignment(Qt::AlignLeft | Qt::AlignTop); // kartın kalanı boş kalsın, yazı üstte

    historyList_ = new HistoryList;
    historyList_->setObjectName(QStringLiteral("historyList"));
    historyList_->setItemDelegate(new HistoryItemDelegate(historyList_));
    historyList_->setUniformItemSizes(true);
    historyList_->setFrameShape(QFrame::NoFrame);
    historyList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    historyList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    historyList_->setMouseTracking(true);
    historyList_->viewport()->setAttribute(Qt::WA_Hover);
    historyList_->setMinimumHeight(HistoryItemDelegate::kRowHeight * 2);
    historyList_->setToolTip(tr("Bir adıma tıklayarak o hâle dönün. Sonraki adımlar silinmez (soluk görünür); "
                                "yeni bir adım uygulanınca silinir."));
    connect(historyList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || static_cast<std::size_t>(row) == history_.position()) return;
        QString error;
        if (!goToStep(static_cast<std::size_t>(row), &error)) QMessageBox::warning(this, tr("Geçmiş"), error);
    });

    auto* footer = new QFrame;
    footer->setObjectName(QStringLiteral("cardFooter"));
    historyFooter_ = footer;
    auto* f = new QHBoxLayout(footer);
    f->setContentsMargins(0, 8, 0, 0);
    f->setSpacing(4);
    f->addWidget(makeToolButton(undoAct_, Qt::ToolButtonTextBesideIcon));
    f->addWidget(makeToolButton(redoAct_, Qt::ToolButtonTextBesideIcon));
    f->addStretch(1);
    f->addWidget(makeToolButton(revertAct_, Qt::ToolButtonTextOnly));

    v->addLayout(head);
    v->addWidget(historyEmpty_);
    v->addWidget(historyList_, 1);
    v->addWidget(historyFooter_);
    return card;
}

void MainWindow::createMenus() {
    QMenu* file = menuBar_->addMenu(tr("&Dosya"));
    file->addAction(openAct_);
    recentMenu_ = file->addMenu(tr("&Son açılanlar"));
    file->addAction(sampleAct_);
    file->addAction(samplesAct_);
    file->addSeparator();
    file->addAction(saveAct_);
    file->addSeparator();
    file->addAction(loadRecipeAct_);
    file->addAction(saveRecipeAct_);
    file->addSeparator();
    file->addAction(quitAct_);

    QMenu* edit = menuBar_->addMenu(tr("Dü&zen"));
    edit->addAction(undoAct_);
    edit->addAction(redoAct_);
    edit->addSeparator();
    edit->addAction(previewAct_);
    edit->addAction(applyAct_);
    edit->addSeparator();
    edit->addAction(revertAct_);
    edit->addSeparator();
    edit->addAction(findAct_);

    QMenu* view = menuBar_->addMenu(tr("&Görünüm"));
    const auto addDock = [view](QDockWidget* dock, const QString& text) {
        QAction* act = dock->toggleViewAction();
        act->setText(text);
        view->addAction(act);
    };
    addDock(dock_, tr("&Filtre paneli"));
    addDock(inspectorDock_, tr("&Denetçi"));
    view->addSeparator();
    view->addAction(splitAct_);
    view->addAction(sideAct_);
    view->addAction(singleAct_);
    view->addSeparator();
    view->addAction(zoomInAct_);
    view->addAction(zoomOutAct_);
    view->addAction(fitAct_);
    view->addAction(actualSizeAct_);
    view->addSeparator();
    view->addAction(fullScreenAct_);

    QMenu* help = menuBar_->addMenu(tr("&Yardım"));
    help->addAction(aboutAct_);
    help->addAction(aboutQtAct_);
}

void MainWindow::createStatusBar() {
    // Sol taraf ipucu ve geçici mesajlar ("Açıldı: ..."); sağda kalıcı bölümler.
    QStatusBar* bar = statusBar();
    bar->setSizeGripEnabled(false);
    statusHint_ = makeLabel({}, "statusHint");
    statusHint_->setObjectName(QStringLiteral("statusHint"));
    bar->addWidget(statusHint_, 1);
    // Geçici mesaj ipucunun yerine geçer. QStatusBar bunu yalnızca görünen bileşenler için yapar; pencere
    // gösterilmeden gelen mesajda (komut satırından açılan dosya) ikisi üst üste binerdi.
    connect(bar, &QStatusBar::messageChanged, statusHint_,
            [this](const QString& message) { statusHint_->setVisible(message.isEmpty()); });
    pixelPosLabel_ = new QLabel;
    pixelPosLabel_->setObjectName(QStringLiteral("pixelPosition"));
    pixelLabel_ = new QLabel;
    pixelLabel_->setObjectName(QStringLiteral("pixelLabel"));
    pixelLabel_->setTextFormat(Qt::RichText);
    pixelLabel_->setToolTip(tr("İmlecin altındaki pikselin girdideki ve sonuçtaki kanal değerleri"));
    sizeLabel_ = new QLabel;
    timeLabel_ = new QLabel;
    timeLabel_->setToolTip(tr("Filtrenin süresi"));
    stepsLabel_ = new QLabel;
    versionLabel_ = new QLabel(QStringLiteral("imglib %1").arg(QString::fromUtf8(imglib::version())));
    for (QLabel* label : {pixelPosLabel_, pixelLabel_, sizeLabel_, timeLabel_, stepsLabel_, versionLabel_})
        bar->addPermanentWidget(label);
    pixelPosLabel_->hide();
    pixelLabel_->hide();
}

void MainWindow::populateFilterTree() {
    const imglib::FilterRegistry& registry = imglib::FilterRegistry::instance();
    const std::vector<const imglib::Filter*> filters = registry.list();
    const QSettings settings;
    const bool remembered = settings.contains(kExpandedKey);
    expanded_ = settings.value(kExpandedKey).toStringList();
    for (const std::string& category : registry.categories()) {
        auto* group = new QTreeWidgetItem(tree_, {bridge::text(category)});
        group->setFlags(Qt::ItemIsEnabled); // kategori seçilemez, yalnızca açılıp kapanır
        int count = 0;
        for (const imglib::Filter* filter : filters) {
            if (filter->category() != category) continue;
            auto* item = new QTreeWidgetItem(group, {bridge::text(filter->name())});
            item->setData(0, Qt::UserRole, bridge::text(filter->id()));
            item->setToolTip(0, bridge::text(filter->description()));
            ++count;
        }
        group->setData(0, FilterItemDelegate::kCountRole, count);
        group->setToolTip(0, tr("%n filtre", nullptr, count));
    }
    // İlk açılışta ilk kategori açık; sonra kullanıcının bıraktığı gibi.
    if (!remembered && tree_->topLevelItemCount() > 0) expanded_ = QStringList{tree_->topLevelItem(0)->text(0)};
    for (int i = 0; i < tree_->topLevelItemCount(); ++i) {
        QTreeWidgetItem* group = tree_->topLevelItem(i);
        group->setExpanded(expanded_.contains(group->text(0)));
    }
    // Kategori hangi yolla açılırsa açılsın hatırlanır: tıklama, ok tuşları ya da seçilen filtrenin
    // görünmesi için kendiliğinden açılma. Arama sırasında açılıp kapananlar geçicidir, kaydedilmez.
    const auto remember = [this](QTreeWidgetItem* group) {
        if (group->parent() != nullptr || !search_->text().trimmed().isEmpty()) return;
        expanded_.removeAll(group->text(0));
        if (group->isExpanded()) expanded_ << group->text(0);
        QSettings().setValue(kExpandedKey, expanded_);
    };
    connect(tree_, &QTreeWidget::itemExpanded, this, remember);
    connect(tree_, &QTreeWidget::itemCollapsed, this, remember);
}

// ---------------------------------------------------------------- dışarıya açık işlemler

bool MainWindow::openFile(const QString& path, QString* error) {
    try {
        imglib::Image image;
        {
            const WaitCursor wait;
            image = imglib::load(bridge::toPath(path));
        }
        const QFileInfo info(path);
        lastDir_ = info.absolutePath();
        setDocument(std::move(image), info.fileName(), info.absoluteFilePath());
        rememberRecent(info.absoluteFilePath());
        // Yalnızca ad: tam yol dar çubukta kesilirdi; başlıktaki dosya adının ipucunda duruyor.
        statusBar()->showMessage(tr("Açıldı: %1").arg(info.fileName()), 5000);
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

    setDocument(bridge::fromQImage(canvas), tr("örnek görüntü"), QString());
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
        if (item->parent() != nullptr) item->parent()->setExpanded(true);
        tree_->setCurrentItem(item);
        tree_->scrollToItem(item);
        params_->setParams(params);
        if (previewHeld_) { // aynı filtre ve ayarlar yeniden seçildi: açık istek, önizleme başlasın
            previewHeld_ = false;
            if (live_->isChecked()) schedulePreview();
        }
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
    previewTimer_->stop();
    const imglib::Filter* filter = selectedFilter();
    // Sürmekte olan hesap ancak bu girdi ve bu filtre içinse beklenir. Başka bir hâlin hesabı (ör. Geri al ile
    // başlayıp İleri al ya da Uygula ile sahipsiz kalan) bekletilen önizlemeyi başlatmamalı: yoksa Kaydet
    // filtrenin ikinci kez uygulanmışını yazardı.
    const bool inFlight = previewer_->isBusy() && requestedFilter_ == filter && requestedInput_ == current_;
    // Canlı önizlemede paneldeki ayarlar; elle önizlemede yalnızca F5 ile istenmiş (sürmekte olan) hesap.
    const bool wanted = (live_->isChecked() && !previewHeld_) || inFlight;
    if (filter != nullptr && current_ && wanted && isPreviewStale()) {
        const bool manualRequest = !live_->isChecked() && inFlight;
        imglib::Params params = manualRequest ? requestedParams_ : params_->params();
        const WaitCursor wait;
        acceptPreview(previewer_->computeNow(filter, std::move(params), current_));
    } else {
        previewer_->cancelPending(); // gösterilen önizleme güncel: bekleyen istek gereksiz
    }
    updateUi();
}

bool MainWindow::undo() {
    if (!history_.canUndo()) return false;
    const QString name = bridge::text(history_.record(history_.position() - 1).step.filter->name());
    QString error;
    if (!goToStep(history_.position() - 1, &error)) {
        QMessageBox::warning(this, tr("Geri alınamadı"), error);
        return false;
    }
    statusBar()->showMessage(tr("Geri alındı: %1").arg(name), 4000);
    return true;
}

bool MainWindow::redo() {
    if (!history_.canRedo()) return false;
    const QString name = bridge::text(history_.record(history_.position()).step.filter->name());
    QString error;
    if (!goToStep(history_.position() + 1, &error)) {
        QMessageBox::warning(this, tr("İleri alınamadı"), error);
        return false;
    }
    statusBar()->showMessage(tr("İleri alındı: %1").arg(name), 4000);
    return true;
}

bool MainWindow::goToStep(std::size_t position, QString* error) {
    if (!history_.hasDocument() || position > history_.size()) {
        if (error != nullptr) *error = tr("Geçmişte böyle bir adım yok.");
        return false;
    }
    if (position == history_.position()) return true;
    try {
        const WaitCursor wait; // atılmış bir ara sonuç yeniden hesaplanabilir
        history_.jumpTo(position);
    } catch (const std::exception& e) {
        if (error != nullptr) *error = bridge::text(e.what());
        refreshHistoryList(); // listedeki seçimi gerçek konuma geri al
        return false;
    }
    historyChanged();
    // Varılan hâlin son adımı paneldeki filtre ve ayarların ta kendisiyse (ör. Uygula → Geri al → İleri al)
    // önizleme Uygula'dan hemen sonraki gibi bekletilir: o filtre ikinci kez uygulanmış görünmesin, öyle
    // kaydedilmesin. Ayar değişince, F5'le ya da başka bir adıma gidince yine hesaplanır.
    setCurrent(history_.current(), !lastStepMatchesPanel());
    return true;
}

bool MainWindow::lastStepMatchesPanel() const {
    if (history_.position() == 0) return false;
    const imglib::PipelineStep& step = history_.record(history_.position() - 1).step;
    const imglib::Filter* filter = selectedFilter();
    // Adımın filtresi ayrı bir nesnedir (Pipeline her adım için yenisini kurar): kimliğe bakılır.
    return filter != nullptr && step.filter->id() == filter->id() && step.params == params_->params();
}

bool MainWindow::isPreviewBusy() const {
    return previewer_ != nullptr && previewer_->isBusy();
}

bool MainWindow::openDropped(const QList<QUrl>& urls, QString* error) {
    const QString path = firstLocalFile(urls);
    switch (dropKind(path)) {
    case DropKind::Image:
        if (!maybeDiscardChanges()) return false;
        return openFile(path, error);
    case DropKind::Recipe:
        if (!current_) {
            if (error != nullptr) *error = tr("Tarifi uygulamak için önce bir görüntü açın.");
            return false;
        }
        return applyRecipe(path, error);
    case DropKind::None:
        break;
    }
    if (error != nullptr)
        *error = path.isEmpty() ? tr("Bırakılan öğe bir dosya değil.")
                                : tr("Desteklenmeyen dosya türü: %1").arg(QDir::toNativeSeparators(path));
    return false;
}

void MainWindow::setCompareMode(CompareMode mode) {
    compareMode_ = mode;
    refreshViews();
    updateUi();
}

MainWindow::CompareMode MainWindow::shownCompareMode() const {
    // Boyu değişen bir sonuç (ör. yeniden boyutlandırma) çizgiyle karşılaştırılamaz.
    if (compareMode_ == CompareMode::Split && !resultMatchesInputSize()) return CompareMode::Side;
    return compareMode_;
}

// ---------------------------------------------------------------- olaylar

void MainWindow::closeEvent(QCloseEvent* event) {
    if (maybeDiscardChanges()) {
        QSettings().setValue(kLastDirKey, lastDir_);
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    const QString path = firstLocalFile(event->mimeData()->urls());
    const DropKind kind = dropKind(path);
    if (kind == DropKind::None) return;
    event->acceptProposedAction();
    emptyState_->setDragging(true);
    dragHint_ = kind == DropKind::Image ? tr("Bırakılınca açılacak: %1").arg(QFileInfo(path).fileName())
                                        : tr("Bırakılınca tarif uygulanacak: %1").arg(QFileInfo(path).fileName());
    updateUi();
}

void MainWindow::dragLeaveEvent(QDragLeaveEvent* event) {
    emptyState_->setDragging(false);
    dragHint_.clear();
    updateUi();
    QMainWindow::dragLeaveEvent(event);
}

void MainWindow::dropEvent(QDropEvent* event) {
    const QList<QUrl> urls = event->mimeData()->urls();
    event->acceptProposedAction();
    emptyState_->setDragging(false);
    dragHint_.clear();
    updateUi();
    // Diyalog açılabilir (kaydedilmemiş değişiklikler): önce sürükleme işlemi bitsin, kaynak uygulama beklemesin.
    QTimer::singleShot(0, this, [this, urls] {
        QString error;
        if (!openDropped(urls, &error) && !error.isEmpty()) QMessageBox::warning(this, tr("Açılamadı"), error);
    });
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == canvas_ && event->type() == QEvent::Resize) {
        layoutOverlays();
    } else if (watched == search_ && event->type() == QEvent::Resize) {
        const QSize hint = searchHint_->sizeHint();
        searchHint_->setGeometry(search_->width() - hint.width() - 10, (search_->height() - hint.height()) / 2,
                                 hint.width(), hint.height());
    } else if (tree_ != nullptr && watched == tree_->viewport() &&
               (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)) {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        QTreeWidgetItem* item = tree_->itemAt(mouse->position().toPoint());
        if (item != nullptr && item->parent() == nullptr && mouse->button() == Qt::LeftButton) {
            toggleCategory(item);
            return true; // seçili filtre ve geçerli öğe değişmesin
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

// ---------------------------------------------------------------- kullanıcı eylemleri

void MainWindow::openDialog() {
    if (!maybeDiscardChanges()) return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Görüntü aç"), lastDir_, tr(kImageFilter));
    if (path.isEmpty()) return;
    QString error;
    if (!openFile(path, &error)) QMessageBox::critical(this, tr("Açılamadı"), error);
}

void MainWindow::openSamplesDialog() {
    const QString folder = samplesFolder();
    if (folder.isEmpty()) {
        QMessageBox::information(this, tr("Örnek görüntüler"), tr("Örnek görüntüler klasörü (samples) bulunamadı."));
        return;
    }
    if (!maybeDiscardChanges()) return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Örnek görüntü aç"), folder, tr(kImageFilter));
    if (path.isEmpty()) return;
    QString error;
    if (!openFile(path, &error)) QMessageBox::critical(this, tr("Açılamadı"), error);
}

QString MainWindow::samplesFolder() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int up = 0; up <= 4; ++up) {
        const QFileInfo candidate(dir.filePath(QStringLiteral("samples")));
        if (candidate.isDir()) return candidate.absoluteFilePath();
        if (!dir.cdUp()) break;
    }
    return {};
}

void MainWindow::openRecent(const QString& path) {
    if (!maybeDiscardChanges()) return;
    QString error;
    if (!openFile(path, &error)) {
        QMessageBox::critical(this, tr("Açılamadı"), error);
        refreshRecent(); // silinmiş olabilir
    }
}

void MainWindow::saveDialog() {
    if (!current_) return;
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
    if (!current_) return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Tarif uygula"), lastDir_, tr(kRecipeFilter));
    if (path.isEmpty()) return;
    QString error;
    if (!applyRecipe(path, &error)) QMessageBox::critical(this, tr("Tarif uygulanamadı"), error);
}

bool MainWindow::saveResult(const QString& path, int jpegQuality, QString* error) {
    if (!current_) {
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
    if (!current_) {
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

        // Her adım geçmişe ayrı girer (tek tek geri alınabilsin). Önce hepsi hesaplanır: bir adım hata
        // verirse geçmiş hiç değişmez.
        std::vector<std::pair<History::Record, History::ImagePtr>> results;
        double total = 0.0;
        {
            const WaitCursor wait;
            History::ImagePtr image = current_;
            for (std::size_t i = 0; i < pipeline.size(); ++i) {
                const imglib::PipelineStep& step = pipeline.steps()[i];
                try {
                    const auto start = std::chrono::steady_clock::now();
                    imglib::FilterOutput out = step.filter->run(*image, step.params);
                    const double ms =
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                    total += ms;
                    image = std::make_shared<const imglib::Image>(std::move(out.image));
                    results.emplace_back(History::Record{step, ms, std::move(out.message)}, image);
                } catch (const std::exception& e) {
                    throw std::runtime_error("adım " + std::to_string(i + 1) + " (" + step.toString() + "): " + e.what());
                }
            }
        }
        for (auto& [record, image] : results) history_.push(std::move(record), std::move(image));
        lastDir_ = QFileInfo(path).absolutePath();
        historyChanged();
        setCurrent(history_.current(), !lastStepMatchesPanel()); // son adım paneldekiyse bekletilir (bkz. goToStep)
        statusBar()->showMessage(
            tr("Tarif uygulandı: %n adım, %1", nullptr, static_cast<int>(pipeline.size())).arg(formatMs(total)), 5000);
        return true;
    } catch (const std::exception& e) {
        if (error != nullptr) *error = name + QStringLiteral(": ") + bridge::text(e.what());
        return false;
    }
}

void MainWindow::applyCurrent() {
    if (!current_) {
        statusBar()->showMessage(tr("Önce bir görüntü açın (Ctrl+O)."), 4000);
        return;
    }
    QString error;
    if (!applySelected(&error) && !error.isEmpty()) QMessageBox::warning(this, tr("Uygulanamadı"), error);
}

void MainWindow::revertToOriginal() {
    if (history_.position() == 0) return;
    QString error;
    if (!goToStep(0, &error)) {
        QMessageBox::warning(this, tr("Orijinale dönülemedi"), error);
        return;
    }
    statusBar()->showMessage(tr("Orijinal görüntüye dönüldü. Adımlar İleri al ile geri gelir."), 5000);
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
    const QTreeWidgetItem* current = tree_->currentItem();
    for (int i = 0; i < tree_->topLevelItemCount(); ++i) {
        QTreeWidgetItem* group = tree_->topLevelItem(i);
        int visible = 0;
        bool holdsCurrent = false;
        for (int j = 0; j < group->childCount(); ++j) {
            QTreeWidgetItem* item = group->child(j);
            const bool match = needle.isEmpty() || item->text(0).contains(needle, Qt::CaseInsensitive) ||
                               item->data(0, Qt::UserRole).toString().contains(needle, Qt::CaseInsensitive) ||
                               item->toolTip(0).contains(needle, Qt::CaseInsensitive);
            item->setHidden(!match);
            if (match) ++visible;
            if (item == current) holdsCurrent = true;
        }
        group->setHidden(visible == 0);
        group->setData(0, FilterItemDelegate::kCountRole, visible); // aramada eşleşen sayısı
        // Arama bitince kullanıcının bıraktığı düzene dön; seçili filtrenin kategorisi açık kalsın.
        group->setExpanded(needle.isEmpty() ? expanded_.contains(group->text(0)) || holdsCurrent : visible > 0);
    }
}

void MainWindow::toggleCategory(QTreeWidgetItem* item) {
    item->setExpanded(!item->isExpanded()); // kaydı itemExpanded / itemCollapsed bağlantısı yapar
}

void MainWindow::onFilterChanged() {
    const imglib::Filter* filter = selectedFilter();
    params_->setFilter(filter);
    previewTimer_->stop();
    previewHeld_ = false;
    if (filter != nullptr && live_->isChecked() && current_) {
        // Önceki sonuç, yenisi gelene kadar ekranda kalır (titreme olmasın); hesap uzarsa revealTimer_ kaldırır.
        requestPreview();
        if (previewFilter_ != nullptr && previewFilter_ != filter) revealTimer_->start();
    } else {
        clearPreview();
        showPreview();
    }
    updateUi();
}

void MainWindow::onParamsChanged() {
    previewHeld_ = false;
    if (live_->isChecked()) schedulePreview();
    updateUi();
}

void MainWindow::onBusyChanged(bool busy) {
    // Kısa hesaplarda göstergeler yanıp sönmesin: ancak 200 ms sürerse görünürler.
    if (busy) {
        if (!busyShown_ && !busyTimer_->isActive()) busyTimer_->start();
    } else {
        busyTimer_->stop();
        busyShown_ = false;
    }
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
    history_.reset(std::move(image));
    documentName_ = name;
    documentPath_ = path;
    setWindowTitle(tr("%1[*] — ImageLab").arg(name));
    historyChanged();
    setCurrent(history_.current(), true);
}

void MainWindow::setCurrent(History::ImagePtr image, bool recomputePreview) {
    current_ = std::move(image);
    previewHeld_ = !recomputePreview;
    inputImage_ = current_ ? bridge::toQImage(*current_) : QImage();
    inputHistogram_ = current_ ? HistogramData::of(*current_) : HistogramData{};
    clearPreview(); // önceki önizleme başka bir girdiye aitti
    if (recomputePreview && live_->isChecked() && selectedFilter() != nullptr && current_) requestPreview();
    showPreview();
    updateUi();
}

void MainWindow::historyChanged() {
    modified_ = history_.position() > 0;
    setWindowModified(modified_);
    refreshHistoryList();
}

void MainWindow::schedulePreview() {
    if (selectedFilter() != nullptr && current_) previewTimer_->start();
}

void MainWindow::requestPreview() {
    previewTimer_->stop();
    previewHeld_ = false; // F5, düğme, canlı önizlemeyi açma ya da zamanlayıcı: hepsi açık istek
    const imglib::Filter* filter = selectedFilter();
    if (filter == nullptr || !current_) return;
    imglib::Params params = params_->params();
    if (!isPreviewStale()) { // gösterilen zaten bu ayarların sonucu
        previewer_->cancelPending();
        updateUi();
        return;
    }
    if (previewer_->isBusy() && requestedFilter_ == filter && requestedInput_ == current_ && requestedParams_ == params)
        return; // aynısı zaten hesaplanıyor
    requestedFilter_ = filter;
    requestedParams_ = params;
    requestedInput_ = current_;
    previewer_->request(filter, std::move(params), current_);
    updateUi();
}

void MainWindow::onPreviewFinished(const PreviewResult& result) {
    if (result.request.serial <= previewSerial_) return; // gösterilenden eski
    if (result.request.input != current_ || result.request.filter != selectedFilter()) return; // başka bir hâl için
    const bool matchesPanel = result.request.params == params_->params();
    if (!matchesPanel && !isPreviewStale()) return; // gösterilen zaten güncel; ara sonuçla değiştirme
    acceptPreview(result);
    // Ara bir sonuçtu (ayar o arada değişti) ve bekleyen yoksa son ayarı da hesapla.
    if (live_->isChecked() && isPreviewStale() && !previewer_->isBusy()) requestPreview();
}

void MainWindow::acceptPreview(const PreviewResult& result) {
    revealTimer_->stop();
    previewSerial_ = std::max(previewSerial_, result.request.serial);
    previewFilter_ = result.request.filter;
    previewParams_ = result.request.params;
    preview_ = result.image;
    resultImage_ = preview_ ? bridge::toQImage(*preview_) : QImage();
    previewMs_ = result.milliseconds;
    previewMessage_ = bridge::text(result.message);
    previewError_ = bridge::text(result.error);
    previewHistogram_ = result.histogram;
    showPreview();
    updateUi();
}

void MainWindow::clearPreview() {
    previewTimer_->stop();
    revealTimer_->stop();
    preview_.reset();
    resultImage_ = QImage();
    previewFilter_ = nullptr;
    previewParams_.clear();
    previewMs_ = 0.0;
    previewMessage_.clear();
    previewError_.clear();
    previewHistogram_ = {};
}

bool MainWindow::applySelected(QString* error) {
    const imglib::Filter* filter = selectedFilter();
    if (filter == nullptr || !current_) {
        if (error != nullptr) *error = !current_ ? tr("Önce bir görüntü açın.") : tr("Önce bir filtre seçin.");
        return false;
    }
    if (isPreviewStale()) { // güncelse yeniden hesaplanmaz
        const WaitCursor wait;
        acceptPreview(previewer_->computeNow(filter, params_->params(), current_));
    }
    if (!preview_) {
        if (error != nullptr) *error = previewError_;
        return false;
    }
    History::Record record;
    try {
        imglib::Pipeline step;
        step.add(filter->id(), previewParams_);
        record.step = step.steps().front();
    } catch (const std::exception& e) {
        if (error != nullptr) *error = bridge::text(e.what());
        return false;
    }
    record.milliseconds = previewMs_;
    record.message = previewMessage_.toStdString();
    history_.push(std::move(record), preview_);
    historyChanged();
    // Sonuç yeni girdi olur. Önizleme bekletilir (previewHeld_): aynı filtre ikinci kez uygulanmış gibi
    // görünmesin ve öyle kaydedilmesin; ayar değişince ya da F5 ile hesaplanır.
    setCurrent(history_.current(), false);
    statusBar()->showMessage(tr("Uygulandı: %1").arg(bridge::text(filter->name())), 4000);
    return true;
}

bool MainWindow::isPreviewStale() const {
    const imglib::Filter* filter = selectedFilter();
    if (filter == nullptr || !current_) return false;
    return previewFilter_ != filter || previewParams_ != params_->params();
}

bool MainWindow::resultMatchesInputSize() const {
    return !preview_ || !current_ || (preview_->width() == current_->width() && preview_->height() == current_->height());
}

const imglib::Image& MainWindow::resultImage() const {
    return preview_ ? *preview_ : *current_;
}

imglib::Pipeline MainWindow::resultPipeline() const {
    imglib::Pipeline pipeline = history_.pipeline();
    if (preview_ && previewFilter_ != nullptr) pipeline.add(previewFilter_->id(), previewParams_);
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

// ---------------------------------------------------------------- son açılanlar

QList<EmptyState::RecentFile> MainWindow::recentFiles() const {
    QSettings settings;
    QList<EmptyState::RecentFile> files;
    const int count = settings.beginReadArray(kRecentKey);
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        files.append({settings.value("path").toString(),
                      QDateTime::fromString(settings.value("opened").toString(), Qt::ISODate)});
    }
    settings.endArray();
    return files;
}

void MainWindow::rememberRecent(const QString& path) {
    if (!recordRecent_) return;
    QList<EmptyState::RecentFile> files = recentFiles();
    files.removeIf([&path](const EmptyState::RecentFile& f) {
        return QFileInfo(f.path).absoluteFilePath().compare(path, Qt::CaseInsensitive) == 0;
    });
    files.prepend({path, QDateTime::currentDateTime()});
    while (files.size() > kMaxRecent) files.removeLast();
    QSettings settings;
    settings.remove(kRecentKey);
    settings.beginWriteArray(kRecentKey, static_cast<int>(files.size()));
    for (int i = 0; i < files.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("path", files[i].path);
        settings.setValue("opened", files[i].opened.toString(Qt::ISODate));
    }
    settings.endArray();
    refreshRecent();
}

void MainWindow::refreshRecent() {
    const QList<EmptyState::RecentFile> files = recentFiles();
    emptyState_->setRecent(files);
    recentMenu_->clear();
    for (const EmptyState::RecentFile& file : files) {
        const QFileInfo info(file.path);
        if (!info.isFile()) continue;
        QAction* act = recentMenu_->addAction(info.fileName());
        act->setToolTip(QDir::toNativeSeparators(info.absoluteFilePath()));
        act->setStatusTip(act->toolTip());
        const QString path = info.absoluteFilePath();
        // Sıraya alınır: menü, eylem tetiklenirken yeniden kurulmasın.
        connect(act, &QAction::triggered, this, [this, path] { openRecent(path); }, Qt::QueuedConnection);
    }
    if (!recentMenu_->isEmpty()) {
        recentMenu_->addSeparator();
        connect(recentMenu_->addAction(tr("Listeyi temizle")), &QAction::triggered, this,
                [this] {
                    QSettings().remove(kRecentKey);
                    refreshRecent();
                },
                Qt::QueuedConnection);
    }
    recentMenu_->setEnabled(!recentMenu_->isEmpty());
}

// ---------------------------------------------------------------- görünüm

void MainWindow::showPreview() {
    refreshViews();
    updateHistogram();
}

void MainWindow::refreshViews() {
    const bool hasImage = current_ != nullptr;
    const CompareMode mode = shownCompareMode();
    stack_->setCurrentIndex(!hasImage ? 0 : mode == CompareMode::Side ? 2 : 1);
    // Programla değiştirilince de yeni sayfa hemen yerleşsin (sığdırma ölçeği doğru hesaplansın).
    if (QWidget* page = stack_->currentWidget(); page->geometry() != stack_->contentsRect())
        page->setGeometry(stack_->contentsRect());

    beforeView_->setImage(inputImage_);
    if (!previewError_.isEmpty()) {
        afterView_->setPlaceholder(tr("Önizleme hesaplanamadı:\n\n%1").arg(previewError_));
        afterView_->setImage(QImage());
    } else if (preview_) {
        afterView_->setImage(resultImage_);
    } else {
        afterView_->setImage(inputImage_); // filtre yok: sonuç = girdi (örtük paylaşım, kopya yok)
    }
    compareView_->setImage(inputImage_);
    compareView_->setCompareImage(resultImage_);
    if (!peekButton_->isDown())
        compareView_->setDisplay(mode == CompareMode::Single ? ImageView::Display::Compare : ImageView::Display::Split);
    updateZoomLabel();
}

void MainWindow::updateZoomLabel() {
    zoomLabel_->setText(QStringLiteral("%%1").arg(std::lround(activeView()->effectiveZoom() * 100.0)));
}

ImageView* MainWindow::activeView() const {
    return shownCompareMode() == CompareMode::Side ? beforeView_ : compareView_;
}

void MainWindow::layoutOverlays() {
    if (canvas_ == nullptr || floatingBar_ == nullptr) return;
    const QRect r = canvas_->rect();
    busyBar_->setGeometry(0, 0, r.width(), 2);

    // Dar tuvalde düğmeler yalnız simge
    const bool compact = r.width() < 660;
    for (QToolButton* button : modeButtons_)
        button->setToolButtonStyle(compact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    fitButton_->setToolButtonStyle(compact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    floatingBar_->adjustSize();
    floatingBar_->move(std::max(8, (r.width() - floatingBar_->width()) / 2), r.height() - floatingBar_->height() - 20);

    // Yan yana görünümde başlıkların altında, ötekilerde en üstte
    const int top = shownCompareMode() == CompareMode::Side && current_ ? 14 + beforeTitle_->sizeHint().height() + 16 : 16;
    statusChip_->adjustSize();
    statusChip_->move((r.width() - statusChip_->width()) / 2, top);
    const int bannerWidth = std::max(200, std::min(520, r.width() - 48));
    const int bannerHeight = errorBanner_->hasHeightForWidth() ? errorBanner_->heightForWidth(bannerWidth)
                                                               : errorBanner_->sizeHint().height();
    errorBanner_->setGeometry((r.width() - bannerWidth) / 2, top, bannerWidth, bannerHeight);
    if (!peekButton_->isDown()) peekButton_->adjustSize();
    peekButton_->move(16, 16);
}

void MainWindow::updateOverlays() {
    const bool hasImage = current_ != nullptr;
    const bool busy = isPreviewBusy();
    const bool stale = isPreviewStale();
    floatingBar_->setVisible(hasImage);
    busyBar_->setRunning(hasImage && busy && busyShown_);

    QString chip;
    bool showKey = false;
    if (hasImage && busy && busyShown_ && stale) {
        chip = tr("Hesaplanıyor…");
    } else if (hasImage && !busy && stale && !live_->isChecked()) {
        chip = previewFilter_ == nullptr ? tr("Önizlenmedi") : tr("Güncel değil");
        showKey = true;
    }
    statusText_->setText(chip);
    statusKey_->setVisible(showKey);
    statusChip_->setVisible(!chip.isEmpty());

    errorText_->setText(previewError_);
    errorBanner_->setVisible(hasImage && !previewError_.isEmpty() && !stale);
    const bool peekable = hasImage && preview_ != nullptr && shownCompareMode() == CompareMode::Single;
    if (!peekable && peekButton_->isDown()) { // basılıyken kip değişti: girdi görünümünde takılı kalmasın
        peekButton_->setDown(false);
        peekButton_->setText(tr("Girdiyi göstermek için basılı tut"));
        compareView_->setDisplay(shownCompareMode() == CompareMode::Single ? ImageView::Display::Compare
                                                                          : ImageView::Display::Split);
    }
    peekButton_->setVisible(peekable);
    for (QWidget* overlay : std::initializer_list<QWidget*>{statusChip_, errorBanner_, floatingBar_, peekButton_, busyBar_})
        overlay->raise();
    layoutOverlays();
}

void MainWindow::updateHistogram() {
    const HistogramData& result = preview_ ? previewHistogram_ : inputHistogram_;
    histogram_->setData(result, inputHistogram_);
    rgbButton_->setEnabled(result.channels == 3);
    if (result.empty()) {
        histogramStats_->clear();
        histogramStats_->hide();
        return;
    }
    const QLocale locale;
    const ToneStats s = toneStats(result.luma);
    QString delta;
    if (preview_ && !inputHistogram_.empty()) {
        const double d = s.mean - toneStats(inputHistogram_.luma).mean;
        delta = QStringLiteral(" ") + muted((d < 0.0 ? QStringLiteral("−") : QStringLiteral("+")) +
                                            locale.toString(std::abs(d), 'f', 1));
    }
    const auto cell = [](const QString& name, const QString& value) {
        return QStringLiteral("<td width=\"33%\"><div style=\"color:%1; font-size:12px\">%2</div>"
                              "<div style=\"font-weight:600\">%3</div></td>")
            .arg(QColor::fromRgba(theme::kMuted).name(), name, value);
    };
    histogramStats_->setText(QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>") +
                             cell(tr("Ortalama"), locale.toString(s.mean, 'f', 1) + delta) +
                             cell(tr("Std. sapma"), locale.toString(s.stddev, 'f', 1)) +
                             cell(tr("Aralık"), QStringLiteral("%1–%2").arg(s.min).arg(s.max)) +
                             QStringLiteral("</tr></table>"));
    histogramStats_->setToolTip(tr("Sonucun parlaklık değerleri; ortalamanın yanında girdiye göre fark"));
    histogramStats_->show();
}

void MainWindow::updateUi() {
    const imglib::Filter* filter = selectedFilter();
    const bool hasImage = current_ != nullptr;
    const bool stale = isPreviewStale();
    const bool busy = isPreviewBusy();
    const auto position = static_cast<int>(history_.position());
    const auto total = static_cast<int>(history_.size());
    const QString steps = position == total ? tr("%n adım", nullptr, position) : tr("%1 / %2 adım").arg(position).arg(total);

    // Başlık çubuğu
    docName_->setVisible(hasImage);
    docName_->setText(docName_->fontMetrics().elidedText(documentName_, Qt::ElideMiddle, 320));
    docName_->setToolTip(QDir::toNativeSeparators(documentPath_));
    docInfo_->setText(hasImage ? describe(*current_) : tr("Görüntü açık değil"));

    // Tuval başlıkları (yan yana görünüm)
    if (position == 0)
        beforeTitle_->setParts(tr("Orijinal"));
    else
        beforeTitle_->setParts(tr("Girdi"), tr("orijinal + %n adım", nullptr, position));
    QString detail; // sığmazsa "…" ile kısalır, tamamı ipucunda
    if (filter != nullptr) {
        detail = bridge::text(filter->name());
        if (hasImage) {
            if (busy && stale)
                detail += tr(" · hesaplanıyor…");
            else if (!previewError_.isEmpty() && !stale)
                detail += tr(" · hata");
            else if (previewFilter_ == nullptr)
                detail += tr(" · önizlemek için F5");
            else if (stale)
                detail += tr(" · güncel değil (F5)");
            else if (!previewMessage_.isEmpty())
                detail += QStringLiteral(" · ") + previewMessage_; // ör. "Otsu eşiği: 117"
        }
    }
    afterTitle_->setParts(tr("Sonuç"), detail);

    // Ayarlar kartı
    setRole(filterTitle_, filter != nullptr ? "filterTitle" : "cardTitle");
    filterTitle_->setText(filter != nullptr ? bridge::text(filter->name()) : tr("Ayarlar"));
    categoryChip_->setVisible(filter != nullptr);
    if (filter != nullptr) categoryChip_->setText(bridge::text(filter->category()));
    description_->setText(filter != nullptr ? bridge::text(filter->description())
                          : hasImage        ? tr("Soldan bir filtre seçin. Ayarları değiştirdikçe sonuç ortada "
                                                 "görünür; Uygula ile kalıcı olur ve sonraki filtre onun üzerine uygulanır.")
                                            : tr("Soldan bir filtre seçin; ayarları burada, önizlemesi ortada görünür."));
    params_->setVisible(filter != nullptr);
    liveRow_->setVisible(filter != nullptr);
    settingsButtons_->setVisible(filter != nullptr);
    liveHint_->setText(live_->isChecked() ? tr("açık") : tr("F5 ile önizle"));
    resultNote_->setText(tr("Sonuç: %1").arg(previewMessage_));
    resultNote_->setVisible(hasImage && !previewMessage_.isEmpty() && !stale);

    // Geçmiş kartı
    const bool hasDocument = history_.hasDocument();
    stepsChip_->setVisible(hasDocument);
    stepsChip_->setText(steps);
    historyEmpty_->setVisible(!hasDocument);
    historyList_->setVisible(hasDocument);
    historyFooter_->setVisible(hasDocument);

    // Filtre paneli
    filterFooter_->setText(hasImage ? tr("%1 filtre, %2 kategori. Çift tık uygular.")
                                          .arg(imglib::FilterRegistry::instance().size())
                                          .arg(tree_->topLevelItemCount())
                                    : tr("Filtreler göz atmak için açık; uygulamak için önce bir görüntü açın."));

    // Durum çubuğu
    QString hint;
    if (!dragHint_.isEmpty())
        hint = dragHint_;
    else if (!hasImage)
        hint = tr("Hazır. Bir görüntü açın ya da pencereye bırakın.");
    else if (compareView_->isSplitShown() && shownCompareMode() == CompareMode::Split)
        hint = tr("Sürükle: bölme çizgisini taşı · tekerlek: yakınlaştır · çift tık: %100 ↔ sığdır");
    else
        hint = tr("Tekerlek: yakınlaştır · sürükle: kaydır · çift tık: %100 ↔ sığdır");
    statusHint_->setText(hint);
    sizeLabel_->setVisible(hasImage);
    const QString inputSize = hasImage ? describe(*current_) : QString();
    const QString outputSize = preview_ ? describe(*preview_) : inputSize;
    sizeLabel_->setText(outputSize == inputSize ? inputSize : inputSize + QStringLiteral(" → ") + outputSize);
    timeLabel_->setVisible(preview_ != nullptr);
    timeLabel_->setText(formatMs(previewMs_));
    stepsLabel_->setVisible(hasImage);
    stepsLabel_->setText(steps);
    versionLabel_->setVisible(!hasImage);

    // Eylemler
    const auto stepName = [this](std::size_t index) { return bridge::text(history_.record(index).step.filter->name()); };
    saveAct_->setEnabled(hasImage);
    loadRecipeAct_->setEnabled(hasImage);
    saveRecipeAct_->setEnabled(hasImage && (position > 0 || preview_ != nullptr));
    undoAct_->setEnabled(history_.canUndo());
    redoAct_->setEnabled(history_.canRedo());
    undoAct_->setText(history_.canUndo() ? tr("&Geri al: %1").arg(stepName(history_.position() - 1)) : tr("&Geri al"));
    redoAct_->setText(history_.canRedo() ? tr("İ&leri al: %1").arg(stepName(history_.position())) : tr("İ&leri al"));
    undoAct_->setToolTip(history_.canUndo() ? tr("Geri al: %1 (Ctrl+Z)").arg(stepName(history_.position() - 1))
                                            : tr("Geri alınacak adım yok (Ctrl+Z)"));
    redoAct_->setToolTip(history_.canRedo() ? tr("İleri al: %1 (Ctrl+Y)").arg(stepName(history_.position()))
                                            : tr("İleri alınacak adım yok (Ctrl+Y)"));
    previewAct_->setEnabled(hasImage && filter != nullptr);
    applyAct_->setEnabled(hasImage && filter != nullptr);
    revertAct_->setEnabled(position > 0);
    for (QAction* act : {zoomInAct_, zoomOutAct_, fitAct_, actualSizeAct_, sideAct_, singleAct_}) act->setEnabled(hasImage);
    const bool sameSize = resultMatchesInputSize();
    splitAct_->setEnabled(hasImage && sameSize);
    splitAct_->setToolTip(sameSize ? tr("Bölünmüş: çizginin solunda girdi, sağında sonuç (B)")
                                   : tr("Bölünmüş karşılaştırma için girdi ile sonuç aynı boyda olmalı; yan yana "
                                        "gösteriliyor"));
    const CompareMode shown = shownCompareMode();
    (shown == CompareMode::Split ? splitAct_ : shown == CompareMode::Side ? sideAct_ : singleAct_)->setChecked(true);
    live_->setEnabled(filter != nullptr);
    defaultsButton_->setEnabled(filter != nullptr && !filter->params().empty());
    previewButton_->setVisible(!live_->isChecked()); // canlı önizlemede gereksiz
    previewButton_->setEnabled(previewAct_->isEnabled());
    applyButton_->setEnabled(applyAct_->isEnabled());

    updateOverlays();
}

void MainWindow::refreshHistoryList() {
    // Satırlar yerinde güncellenir (bu işlev listenin kendi sinyalinden de çağrılır: öğe silmek güvenli değil).
    const QSignalBlocker blocker(historyList_);
    const int rows = history_.hasDocument() ? static_cast<int>(history_.size()) + 1 : 0;
    while (historyList_->count() > rows) delete historyList_->takeItem(historyList_->count() - 1);
    while (historyList_->count() < rows) historyList_->addItem(new QListWidgetItem);
    const int position = static_cast<int>(history_.position());
    for (int row = 0; row < rows; ++row) {
        QListWidgetItem* item = historyList_->item(row);
        if (row == 0) {
            item->setText(tr("Orijinal"));
            item->setData(HistoryItemDelegate::kDetailRole,
                          documentPath_.isEmpty() ? documentName_ : QFileInfo(documentPath_).fileName());
            item->setToolTip((documentPath_.isEmpty() ? documentName_ : QDir::toNativeSeparators(documentPath_)) +
                             QStringLiteral("\n") + describe(*history_.original()));
        } else {
            const History::Record& rec = history_.record(static_cast<std::size_t>(row - 1));
            item->setText(bridge::text(rec.step.filter->name()));
            item->setData(HistoryItemDelegate::kDetailRole, bridge::text(rec.step.toString()));
            QString tip = bridge::text(rec.step.toString()) + QStringLiteral("\n") + formatMs(rec.milliseconds);
            if (!rec.message.empty()) tip += QStringLiteral(" · ") + bridge::text(rec.message);
            if (row > position) tip += QStringLiteral("\n") + tr("Geri alındı: İleri al ile ya da tıklayarak geri gelir.");
            item->setToolTip(tip);
        }
        const bool undone = row > position; // ileri alınabilir
        QFont font = historyList_->font();
        font.setItalic(undone);
        item->setFont(font);
        item->setData(HistoryItemDelegate::kUndoneRole, undone);
    }
    historyList_->setCurrentRow(rows > 0 ? position : -1);
    if (rows > 0) historyList_->scrollToItem(historyList_->item(position));
}

void MainWindow::showPixel(QPointF position) {
    if (position.x() < 0.0 || !current_) {
        pixelPosLabel_->clear();
        pixelPosLabel_->hide();
        pixelLabel_->clear();
        pixelLabel_->hide();
        return;
    }
    const auto pixelAt = [position](const imglib::Image& img) {
        return QPoint(std::clamp(static_cast<int>(position.x() * img.width()), 0, img.width() - 1),
                      std::clamp(static_cast<int>(position.y() * img.height()), 0, img.height() - 1));
    };
    // Kanal değerleri ve renk örneği (■): "255 219 139"
    const auto probe = [](const imglib::Image& img, QPoint p) {
        QStringList parts;
        for (int c = 0; c < img.channels(); ++c) parts << QString::number(int(img.at(p.x(), p.y(), c)));
        const int r = img.at(p.x(), p.y(), 0);
        const int g = img.channels() >= 3 ? img.at(p.x(), p.y(), 1) : r;
        const int b = img.channels() >= 3 ? img.at(p.x(), p.y(), 2) : r;
        return QStringLiteral("<span style=\"color:rgb(%1,%2,%3)\">■</span> %4")
            .arg(r)
            .arg(g)
            .arg(b)
            .arg(parts.join(QLatin1Char(' ')));
    };
    const imglib::Image& input = *current_;
    const QPoint in = pixelAt(input);
    pixelPosLabel_->setText(tr("x %1, y %2").arg(in.x()).arg(in.y()));
    pixelPosLabel_->show();
    QString text = tr("girdi") + QStringLiteral(" ") + probe(input, in);
    if (preview_) {
        const QPoint out = pixelAt(*preview_);
        text += QStringLiteral(" <span style=\"color:%1\">→</span> ").arg(QColor::fromRgba(theme::kFaint).name()) +
                (out == in ? tr("sonuç") : tr("sonuç (%1, %2)").arg(out.x()).arg(out.y())) + QStringLiteral(" ") +
                probe(*preview_, out);
    }
    pixelLabel_->setText(text);
    pixelLabel_->show();
}
