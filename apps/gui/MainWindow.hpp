#pragma once
// Ana pencere: solda filtre ağacı + otomatik ayar paneli, ortada önce / sonra görünümleri.
//
// Durum modeli:
//   original_  dosyadan açılan görüntü
//   current_   uygulanan adımlardan sonraki görüntü: seçili filtrenin girdisi (sol panel)
//   preview_   seçili filtrenin current_ üzerindeki sonucu (sağ panel); "Uygula" ile current_ olur
//   applied_   uygulanan adımlar: komut satırıyla aynı biçimde tarif olarak kaydedilebilir

#include <imglib/Filter.hpp>
#include <imglib/Image.hpp>
#include <imglib/Pipeline.hpp>

#include <QMainWindow>
#include <QString>

#include <string_view>

class ImageView;
class ParamPanel;
class QAction;
class QCheckBox;
class QDockWidget;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

    // Komut satırı ve otomatik kontroller de bunları kullanır. Hata → false ve *error.
    bool openFile(const QString& path, QString* error = nullptr);
    void openSample();
    bool selectFilter(std::string_view stepText, QString* error = nullptr); // "gamma gamma=2"
    bool applyStep(std::string_view stepText, QString* error = nullptr);    // seç + uygula
    bool applyRecipe(const QString& path, QString* error = nullptr);        // tarif dosyasını uygula
    bool saveResult(const QString& path, int jpegQuality = 92, QString* error = nullptr); // sağ paneldeki sonuç
    bool saveRecipe(const QString& path, QString* error = nullptr); // sonucu üreten adımlar
    void flushPreview(); // bekleyen önizlemeyi hemen hesapla (ekran görüntüsünden önce)

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    // Kurulum
    void createActions();
    void createCentral();
    void createDock();
    void createMenus();
    void createToolBar();
    void createStatusBar();
    void populateFilterTree();

    // Kullanıcı eylemleri
    void openDialog();
    void saveDialog();
    void saveRecipeDialog();
    void loadRecipeDialog();
    void applyCurrent();
    void revertToOriginal();
    void showAbout();
    void filterTree(const QString& text);
    void onFilterChanged();
    void onParamsChanged();

    // İşlem
    [[nodiscard]] const imglib::Filter* selectedFilter() const;
    [[nodiscard]] QTreeWidgetItem* itemFor(std::string_view id) const;
    void setDocument(imglib::Image image, const QString& name, const QString& path);
    void setCurrent(imglib::Image image, bool recomputePreview);
    void schedulePreview();
    void computePreview();
    void clearPreview();
    bool applySelected(QString* error);
    [[nodiscard]] bool isPreviewStale() const;
    [[nodiscard]] const imglib::Image& resultImage() const; // sağ panelde görünen
    [[nodiscard]] imglib::Pipeline resultPipeline() const;  // resultImage'ı üreten adımlar
    bool maybeDiscardChanges();
    [[nodiscard]] QString suggestedPath(const QString& suffix) const;

    // Görünüm
    void showPreview();
    void updateUi();

    // Durum
    imglib::Image original_;
    imglib::Image current_;
    imglib::Image preview_;
    const imglib::Filter* previewFilter_ = nullptr; // önizleme hangi filtreyle hesaplandı (yoksa nullptr)
    imglib::Params previewParams_;
    double previewMs_ = 0.0;
    QString previewMessage_;
    QString previewError_;
    imglib::Pipeline applied_;
    QString documentName_;
    QString documentPath_;
    QString lastDir_;
    bool modified_ = false;

    // Bileşenler
    QDockWidget* dock_ = nullptr;
    QLineEdit* search_ = nullptr;
    QTreeWidget* tree_ = nullptr;
    QGroupBox* paramsBox_ = nullptr;
    QLabel* description_ = nullptr;
    ParamPanel* params_ = nullptr;
    QCheckBox* live_ = nullptr;
    QPushButton* defaultsButton_ = nullptr;
    QPushButton* previewButton_ = nullptr;
    QPushButton* applyButton_ = nullptr;
    QLabel* beforeTitle_ = nullptr;
    QLabel* afterTitle_ = nullptr;
    ImageView* beforeView_ = nullptr;
    ImageView* afterView_ = nullptr;
    QLabel* sizeLabel_ = nullptr;
    QLabel* timeLabel_ = nullptr;
    QLabel* stepsLabel_ = nullptr;
    QTimer* previewTimer_ = nullptr;

    QAction* openAct_ = nullptr;
    QAction* sampleAct_ = nullptr;
    QAction* saveAct_ = nullptr;
    QAction* saveRecipeAct_ = nullptr;
    QAction* loadRecipeAct_ = nullptr;
    QAction* quitAct_ = nullptr;
    QAction* previewAct_ = nullptr;
    QAction* applyAct_ = nullptr;
    QAction* revertAct_ = nullptr;
    QAction* fullScreenAct_ = nullptr;
    QAction* aboutAct_ = nullptr;
    QAction* aboutQtAct_ = nullptr;
};
