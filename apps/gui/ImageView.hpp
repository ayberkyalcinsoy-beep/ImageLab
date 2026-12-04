#pragma once
// Görüntüyü pencereye sığdırarak gösteren basit görünüm. Ölçeklenmiş kopya önbellekte tutulur,
// böylece büyük görüntülerde her boyamada yeniden ölçekleme yapılmaz.

#include <QImage>
#include <QPixmap>
#include <QString>
#include <QWidget>

class ImageView : public QWidget {
    Q_OBJECT

public:
    explicit ImageView(QWidget* parent = nullptr);

    void setImage(const QImage& image);
    void setPlaceholder(const QString& text);
    [[nodiscard]] const QImage& image() const noexcept { return image_; }

    [[nodiscard]] QSize sizeHint() const override { return {480, 360}; }
    [[nodiscard]] QSize minimumSizeHint() const override { return {160, 120}; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QImage image_;
    QPixmap cache_; // ekrandaki boyuta ölçeklenmiş kopya
    QString placeholder_;
};
