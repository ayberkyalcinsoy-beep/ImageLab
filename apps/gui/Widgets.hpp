#pragma once
// Temanın özel çizilen küçük bileşenleri.
//   ParamSlider  kaydırıcı: tek yönlü (soldan) ya da iki yönlü (sıfırdan) dolar; tıklanan yere atlar
//   Switch       açma / kapama anahtarı (QCheckBox: mevcut sinyaller ve testler aynen çalışır)
//   BusyBar      2 px'lik kayan çubuk: arka planda hesap sürüyor
//   WheelGuard   odakta olmayan kaydırıcı / kutu tekerlekle değişmesin (panel kaydırılırken)
//   CaptionLabel tuval başlığı: kalın ad + soluk ayrıntı; sığmayan kısım "…" ile kısalır

#include <QCheckBox>
#include <QLabel>
#include <QObject>
#include <QSlider>
#include <QVariantAnimation>
#include <QWidget>

#include <optional>

class ParamSlider : public QSlider {
    Q_OBJECT

public:
    explicit ParamSlider(QWidget* parent = nullptr);

    // Dolgunun başladığı değer. Verilmezse minimum (tek yönlü); aralığın içindeyse iki yönlü
    // (ör. parlaklık −255…255: dolgu 0'dan başlar, 0'da ince bir çentik görünür).
    void setOrigin(std::optional<int> value);
    [[nodiscard]] bool isBipolar() const;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    [[nodiscard]] double xFor(int value) const;
    [[nodiscard]] int valueAt(double x) const;

    std::optional<int> origin_;
};

class Switch : public QCheckBox {
    Q_OBJECT

public:
    explicit Switch(const QString& text, QWidget* parent = nullptr);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent* event) override;
    [[nodiscard]] bool hitButton(const QPoint& pos) const override;
};

class BusyBar : public QWidget {
    Q_OBJECT

public:
    explicit BusyBar(QWidget* parent = nullptr);
    void setRunning(bool on); // görünür + kayar / gizli

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVariantAnimation animation_;
};

class WheelGuard : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    static void install(QWidget* widget); // uygulama ömrü boyunca tek koruyucu

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
};

// "Sonuç  Nesne sayma · 11 nesne bulundu · Otsu eşiği 117 · açık nesneler": ad kalın, ayrıntı soluk yazılır.
// Dar sütunda ayrıntı (gerekirse ad da) sağdan "…" ile kısaltılır ve tam metin ipucunda görünür; QLabel yalnızca
// kesip atardı. text() her zaman tam metni (zengin metin) döndürür: genişlikten bağımsızdır.
class CaptionLabel : public QLabel {
    Q_OBJECT

public:
    explicit CaptionLabel(QWidget* parent = nullptr);

    void setParts(const QString& title, const QString& detail = {});
    [[nodiscard]] const QString& title() const noexcept { return title_; }
    [[nodiscard]] const QString& detail() const noexcept { return detail_; }
    [[nodiscard]] bool isElided() const; // bu genişlikte metnin tamamı sığmıyor
    [[nodiscard]] QString shownText() const; // ekranda görünen (kısaltılmış) düz metin

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct Layout {
        QString title;
        QString detail;
        int detailX = 0;
    };
    [[nodiscard]] Layout layout() const;
    [[nodiscard]] QFont titleFont() const { return font(); } // stil sayfası: font-weight 600
    [[nodiscard]] QFont detailFont() const;
    void updateToolTip();

    QString title_;
    QString detail_;
};
