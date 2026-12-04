#pragma once
// Görüntü görünümü: pencereye sığdırma ya da yakınlaştırma (%5 – %3200) ve kaydırma; isteğe bağlı
// olarak ikinci bir görüntüyle karşılaştırma.
//   tekerlek: imlecin altındaki nokta yerinde kalarak yakınlaştır / uzaklaştır
//   sürükle: kaydır; bölünmüş karşılaştırmada çizginin yanında (görüntü sığıyorsa her yerde) çizgiyi taşı
//   çift tık: %100 ↔ pencereye sığdır
// Görünümler viewChanged → setView ile birbirine bağlanır: aynı yere aynı ölçekte bakarlar.
// Ölçeklenmiş kopyalar önbellekte tutulur: büyük görüntülerde her boyamada yeniden ölçekleme yapılmaz,
// büyütmede yalnızca görünen parça çizilir.

#include <QImage>
#include <QMargins>
#include <QPixmap>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>

class ImageView : public QWidget {
    Q_OBJECT

public:
    static constexpr double kMinZoom = 0.05;
    static constexpr double kMaxZoom = 32.0;
    static constexpr double kZoomStep = 1.25; // tekerleğin bir çentiği

    // Ne çizilir: ana görüntü, karşılaştırma görüntüsü ya da ikisi birden (çizginin solunda ana, sağında
    // karşılaştırma görüntüsü). Karşılaştırma görüntüsü yoksa her durumda ana görüntü çizilir.
    enum class Display { Image, Compare, Split };

    explicit ImageView(QWidget* parent = nullptr);

    void setImage(const QImage& image); // yakınlaştırma ve konum korunur
    void setCompareImage(const QImage& image);
    void setDisplay(Display display);
    void setPlaceholder(const QString& text);
    // Sığdırırken boş bırakılacak kenarlar (ör. altta yüzen araç çubuğu). Büyütünce görüntü bu kenarların
    // altına da uzanır.
    void setFitMargins(const QMargins& margins);

    [[nodiscard]] const QImage& image() const noexcept { return base_.image; }
    [[nodiscard]] const QImage& compareImage() const noexcept { return compare_.image; }
    [[nodiscard]] Display display() const noexcept { return display_; }
    [[nodiscard]] bool isSplitShown() const noexcept; // iki görüntü de var ve bölünmüş çiziliyor
    [[nodiscard]] const QImage& shownImage() const noexcept; // şu an görünen (bölünmüşte çizginin solundaki)
    [[nodiscard]] QRectF imageRect() const;                  // görüntünün pencere koordinatlarındaki yeri

    // Bölme çizgisinin yeri: görüntünün ekranda görünen kısmının genişliğine oranla (0–1).
    [[nodiscard]] double split() const noexcept { return split_; }
    void setSplit(double fraction);

    // 0 = pencereye sığdır; aksi hâlde ekran pikseli / görüntü pikseli (1 = %100).
    [[nodiscard]] double zoom() const noexcept { return zoom_; }
    [[nodiscard]] bool isFit() const noexcept { return zoom_ == 0.0; }
    [[nodiscard]] double effectiveZoom() const; // sığdırmada hesaplanan oran dahil
    // Görünümün ortasındaki nokta, görüntü boyuna oranla (0–1).
    [[nodiscard]] QPointF center() const noexcept { return center_; }

    void setView(double zoom, QPointF center); // eşitleme için: viewChanged yaymaz
    void zoomIn();
    void zoomOut();
    void fitToWindow();
    void actualSize();

    [[nodiscard]] QSize sizeHint() const override { return {480, 360}; }
    [[nodiscard]] QSize minimumSizeHint() const override { return {160, 120}; }

signals:
    void viewChanged(double zoom, QPointF center); // kullanıcı yakınlaştırınca ya da kaydırınca
    void zoomLevelChanged(double effectiveZoom);   // görünen ölçek değişti (pencere boyutu değişince de)
    void hovered(QPointF position);                // imlecin altındaki nokta (0–1); görüntü dışında (−1, −1)
    void splitChanged(double fraction);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Layer {
        QImage image;
        QPixmap scaled; // küçültülmüş (ya da sığdırılmış) bütün görüntü
        QPixmap full;   // büyütmede kaynak
    };
    enum class Drag { None, Pan, Split };

    [[nodiscard]] const Layer& shownLayer() const noexcept; // ölçüyü belirleyen katman
    [[nodiscard]] QRectF frame() const;                     // sığdırma kenarları çıkarılmış alan
    [[nodiscard]] double fitScale() const;                  // mantıksal piksel / görüntü pikseli
    [[nodiscard]] double scale() const;
    [[nodiscard]] QRectF visibleRect() const;
    [[nodiscard]] bool canPan() const;
    [[nodiscard]] double dividerX() const;
    [[nodiscard]] bool grabsDivider(QPointF position) const;
    void setSplitAt(double x);
    void zoomAt(double zoom, QPointF anchor); // anchor: yerinde kalacak pencere noktası; viewChanged yayar
    void clampCenter();
    void updateCursor(QPointF position);
    void reportHover(QPointF position);
    void notifyZoom();
    void changed(); // görüntü ya da görünüm değişti: konumu sınırla, imleci ve ölçeği güncelle, çiz
    void drawLayer(QPainter& painter, Layer& layer, const QRectF& area, const QRectF& clip);
    void drawSplit(QPainter& painter, const QRectF& visible);

    Layer base_;
    Layer compare_;
    Display display_ = Display::Image;
    QString placeholder_;
    QMargins fitMargins_{6, 6, 6, 6};
    double zoom_ = 0.0;
    QPointF center_{0.5, 0.5};
    double split_ = 0.5;
    Drag drag_ = Drag::None;
    QPointF dragStart_;
    QPointF dragCenter_;
    bool hovering_ = false;
    double reportedZoom_ = -1.0;
};
