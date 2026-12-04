#pragma once
// Ana pencere (Faz 5 tasarımı, "Ana pencere" panosu):
//   üstte başlık çubuğu: menüler, açık belge, geri al / ileri al, Aç, Kaydet
//   solda filtre paneli: arama ve kategorilere ayrılmış ağaç
//   ortada tuval: önce / sonra karşılaştırması (bölünmüş, yan yana ya da tek) ve yüzen araç çubuğu;
//                 görüntü yokken karşılama ekranı (bırakma alanı, son açılanlar, kısayollar)
//   sağda denetçi: histogram, seçili filtrenin ayarları, geçmiş
//   altta durum çubuğu: imlecin altındaki piksel, boyut, süre, adım sayısı
//
// Durum modeli:
//   history_   orijinal + uygulanan adımlar ve sonuçları: geri al / ileri al, tarif olarak kaydet
//   current_   geçmişteki o anki görüntü: seçili filtrenin girdisi ("önce")
//   preview_   seçili filtrenin current_ üzerindeki sonucu ("sonra"); "Uygula" ile geçmişe eklenir
// Önizleme arka planda hesaplanır (Previewer): pencere büyük görüntülerde de donmaz. Gösterilen
// önizleme her zaman tutarlı bir üçlüdür: preview_ = previewFilter_(current_, previewParams_).

#include "EmptyState.hpp"
#include "HistogramView.hpp"
#include "History.hpp"

#include <imglib/Filter.hpp>
#include <imglib/Image.hpp>
#include <imglib/Pipeline.hpp>

#include <QImage>
#include <QList>
#include <QMainWindow>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <cstddef>
#include <optional>
#include <string_view>

class BusyBar;
class CaptionLabel;
class ImageView;
class ParamPanel;
class Previewer;
class Switch;
struct PreviewResult;
class QAction;
class QActionGroup;
class QDockWidget;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QMenuBar;
class QPushButton;
class QStackedWidget;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    // Önce / sonra karşılaştırması: bölünmüş (çizginin solu önce, sağı sonra), yan yana, tek (yalnız sonuç;
    // basılı tutunca girdi). Girdi ile sonucun boyu farklıysa bölünmüş yerine yan yana gösterilir.
    enum class CompareMode { Split, Side, Single };

    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Komut satırı ve otomatik kontroller de bunları kullanır. Hata → false ve *error.
    bool openFile(const QString& path, QString* error = nullptr);
    void openSample();
    bool selectFilter(std::string_view stepText, QString* error = nullptr); // "gamma gamma=2"
    bool applyStep(std::string_view stepText, QString* error = nullptr);    // seç + uygula
    bool applyRecipe(const QString& path, QString* error = nullptr);        // tarif dosyasını uygula
    bool saveResult(const QString& path, int jpegQuality = 92, QString* error = nullptr); // görünen sonuç
    bool saveRecipe(const QString& path, QString* error = nullptr); // sonucu üreten adımlar
    bool openDropped(const QList<QUrl>& urls, QString* error = nullptr); // görüntü açar ya da tarif uygular
    // Bekleyen ya da arka planda süren önizlemeyi tamamla (eşzamanlı; ekran görüntüsü ve kayıttan önce).
    void flushPreview();

    // Geçmiş
    bool undo();
    bool redo();
    bool goToStep(std::size_t position, QString* error = nullptr); // 0 = orijinal
    [[nodiscard]] const History& history() const noexcept { return history_; }
    [[nodiscard]] bool isPreviewBusy() const;

    // Karşılaştırma görünümü
    void setCompareMode(CompareMode mode);
    [[nodiscard]] CompareMode compareMode() const noexcept { return compareMode_; } // seçilen
    [[nodiscard]] CompareMode shownCompareMode() const;                             // gösterilen
    [[nodiscard]] static std::optional<CompareMode> compareModeFromName(const QString& name); // split | side | single

    // Açılan dosyalar "son açılanlar" listesine yazılsın mı (otomatik kontrollerde kapatılır).
    void setRecordRecent(bool on) noexcept { recordRecent_ = on; }

    // Deneme görüntüleri klasörü: dağıtım paketinde programın yanındaki "samples", derleme klasöründen
    // çalışırken kaynak ağacındaki (birkaç üst klasörde aranır). Bulunamazsa boş metin.
    [[nodiscard]] static QString samplesFolder();

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // Kurulum
    void createActions();
    void createHeader();
    void createFilterPanel();
    void createCanvas();
    void createInspector();
    [[nodiscard]] QWidget* createHistogramCard();
    [[nodiscard]] QWidget* createSettingsCard();
    [[nodiscard]] QWidget* createHistoryCard();
    void createMenus();
    void createStatusBar();
    void populateFilterTree();

    // Kullanıcı eylemleri
    void openDialog();
    void openSamplesDialog();
    void openRecent(const QString& path);
    void saveDialog();
    void saveRecipeDialog();
    void loadRecipeDialog();
    void applyCurrent();
    void revertToOriginal();
    void showAbout();
    void filterTree(const QString& text);
    void toggleCategory(QTreeWidgetItem* item);
    void onFilterChanged();
    void onParamsChanged();
    void onBusyChanged(bool busy);

    // İşlem
    [[nodiscard]] const imglib::Filter* selectedFilter() const;
    [[nodiscard]] QTreeWidgetItem* itemFor(std::string_view id) const;
    void setDocument(imglib::Image image, const QString& name, const QString& path);
    void setCurrent(History::ImagePtr image, bool recomputePreview);
    void historyChanged(); // değişti işareti + geçmiş listesi
    void schedulePreview();
    void requestPreview();
    void onPreviewFinished(const PreviewResult& result);
    void acceptPreview(const PreviewResult& result);
    void clearPreview();
    bool applySelected(QString* error);
    [[nodiscard]] bool lastStepMatchesPanel() const; // geçmişin son etkin adımı = paneldeki filtre + ayarlar
    [[nodiscard]] bool isPreviewStale() const;
    [[nodiscard]] bool resultMatchesInputSize() const;
    [[nodiscard]] const imglib::Image& resultImage() const; // görünen sonuç (current_ boş olmamalı)
    [[nodiscard]] imglib::Pipeline resultPipeline() const;  // resultImage'ı üreten adımlar
    bool maybeDiscardChanges();
    [[nodiscard]] QString suggestedPath(const QString& suffix) const;

    // Son açılanlar
    [[nodiscard]] QList<EmptyState::RecentFile> recentFiles() const;
    void rememberRecent(const QString& path);
    void refreshRecent();

    // Görünüm
    void showPreview();
    void refreshViews();
    void updateUi();
    void updateOverlays();
    void layoutOverlays();
    void updateZoomLabel();
    void updateHistogram();
    void refreshHistoryList();
    void showPixel(QPointF position);
    [[nodiscard]] ImageView* activeView() const;

    // Durum
    History history_;
    History::ImagePtr current_;
    History::ImagePtr preview_;
    QImage inputImage_;  // current_'ın Qt kopyası: görünümler paylaşır (piksel kopyası yok)
    QImage resultImage_; // preview_'ın Qt kopyası
    const imglib::Filter* previewFilter_ = nullptr; // önizleme hangi filtreyle hesaplandı (yoksa nullptr)
    imglib::Params previewParams_;
    double previewMs_ = 0.0;
    QString previewMessage_;
    QString previewError_;
    quint64 previewSerial_ = 0; // gösterilen önizlemenin sıra numarası (eski sonuçlar atılır)
    // Uygula'dan hemen sonra: seçili filtre yeni girdide kendiliğinden yeniden önizlenmez (Kaydet ve ekran
    // görüntüsü de hesaplatmaz), yoksa aynı filtre ikinci kez uygulanmış olurdu. Ayar değişince, filtre
    // seçilince, F5'le ya da geçmişte gezinince biter.
    bool previewHeld_ = false;
    HistogramData inputHistogram_;
    HistogramData previewHistogram_;
    const imglib::Filter* requestedFilter_ = nullptr; // son istenen önizleme (aynısını tekrar isteme)
    imglib::Params requestedParams_;
    History::ImagePtr requestedInput_;
    QString documentName_;
    QString documentPath_;
    QString lastDir_;
    QString dragHint_;    // sürüklenen dosya için durum çubuğu yazısı
    QStringList expanded_; // kullanıcının açık bıraktığı kategoriler
    CompareMode compareMode_ = CompareMode::Split;
    bool modified_ = false;
    bool busyShown_ = false; // hesap kısa sürede bitmedi: meşgul göstergeleri görünür
    bool recordRecent_ = true;

    // Bileşenler
    Previewer* previewer_ = nullptr;
    QMenuBar* menuBar_ = nullptr;
    QMenu* recentMenu_ = nullptr;
    QLabel* docName_ = nullptr;
    QLabel* docInfo_ = nullptr;
    QDockWidget* dock_ = nullptr;
    QDockWidget* inspectorDock_ = nullptr;
    QLineEdit* search_ = nullptr;
    QLabel* searchHint_ = nullptr;
    QTreeWidget* tree_ = nullptr;
    QLabel* filterFooter_ = nullptr;

    QWidget* canvas_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    EmptyState* emptyState_ = nullptr;
    ImageView* compareView_ = nullptr; // bölünmüş ve tek
    ImageView* beforeView_ = nullptr;  // yan yana: girdi
    ImageView* afterView_ = nullptr;   // yan yana: sonuç
    CaptionLabel* beforeTitle_ = nullptr;
    CaptionLabel* afterTitle_ = nullptr;
    BusyBar* busyBar_ = nullptr;
    QFrame* statusChip_ = nullptr;
    QLabel* statusText_ = nullptr;
    QLabel* statusKey_ = nullptr;
    QFrame* errorBanner_ = nullptr;
    QLabel* errorText_ = nullptr;
    QFrame* floatingBar_ = nullptr;
    QList<QToolButton*> modeButtons_;
    QToolButton* fitButton_ = nullptr;
    QLabel* zoomLabel_ = nullptr;
    QToolButton* peekButton_ = nullptr;

    HistogramView* histogram_ = nullptr;
    QToolButton* lumaButton_ = nullptr;
    QToolButton* rgbButton_ = nullptr;
    QToolButton* logButton_ = nullptr;
    QLabel* histogramStats_ = nullptr;
    QLabel* filterTitle_ = nullptr;
    QLabel* categoryChip_ = nullptr;
    QLabel* description_ = nullptr;
    ParamPanel* params_ = nullptr;
    QLabel* resultNote_ = nullptr;
    QWidget* liveRow_ = nullptr;
    Switch* live_ = nullptr;
    QLabel* liveHint_ = nullptr;
    QWidget* settingsButtons_ = nullptr;
    QPushButton* defaultsButton_ = nullptr;
    QPushButton* previewButton_ = nullptr;
    QPushButton* applyButton_ = nullptr;
    QLabel* stepsChip_ = nullptr;
    QLabel* historyEmpty_ = nullptr;
    QListWidget* historyList_ = nullptr;
    QWidget* historyFooter_ = nullptr;

    QLabel* statusHint_ = nullptr;
    QLabel* pixelPosLabel_ = nullptr;
    QLabel* pixelLabel_ = nullptr;
    QLabel* sizeLabel_ = nullptr;
    QLabel* timeLabel_ = nullptr;
    QLabel* stepsLabel_ = nullptr;
    QLabel* versionLabel_ = nullptr;

    QTimer* previewTimer_ = nullptr; // kaydırıcı sürüklenirken istekleri birleştirir
    QTimer* revealTimer_ = nullptr;  // filtre değişip hesap uzarsa eski filtrenin sonucunu kaldırır
    QTimer* busyTimer_ = nullptr;    // kısa hesaplarda meşgul göstergeleri yanıp sönmesin

    QAction* openAct_ = nullptr;
    QAction* sampleAct_ = nullptr;
    QAction* samplesAct_ = nullptr;
    QAction* saveAct_ = nullptr;
    QAction* saveRecipeAct_ = nullptr;
    QAction* loadRecipeAct_ = nullptr;
    QAction* quitAct_ = nullptr;
    QAction* undoAct_ = nullptr;
    QAction* redoAct_ = nullptr;
    QAction* previewAct_ = nullptr;
    QAction* applyAct_ = nullptr;
    QAction* revertAct_ = nullptr;
    QAction* findAct_ = nullptr;
    QActionGroup* compareGroup_ = nullptr;
    QAction* splitAct_ = nullptr;
    QAction* sideAct_ = nullptr;
    QAction* singleAct_ = nullptr;
    QAction* zoomInAct_ = nullptr;
    QAction* zoomOutAct_ = nullptr;
    QAction* fitAct_ = nullptr;
    QAction* actualSizeAct_ = nullptr;
    QAction* fullScreenAct_ = nullptr;
    QAction* aboutAct_ = nullptr;
    QAction* aboutQtAct_ = nullptr;
};
