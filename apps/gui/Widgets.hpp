#pragma once
// Temanın özel çizilen küçük bileşenleri.
//   ParamSlider  kaydırıcı: tek yönlü (soldan) ya da iki yönlü (sıfırdan) dolar; tıklanan yere atlar
//   Switch       açma / kapama anahtarı (QCheckBox: mevcut sinyaller ve testler aynen çalışır)
//   BusyBar      2 px'lik kayan çubuk: arka planda hesap sürüyor
//   WheelGuard   odakta olmayan kaydırıcı / kutu tekerlekle değişmesin (panel kaydırılırken)

#include <QCheckBox>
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
