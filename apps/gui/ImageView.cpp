#include "ImageView.hpp"

#include <QFontMetrics>
#include <QPainter>

ImageView::ImageView(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ImageView::setImage(const QImage& image) {
    image_ = image;
    cache_ = QPixmap();
    update();
}

void ImageView::setPlaceholder(const QString& text) {
    placeholder_ = text;
    update();
}

void ImageView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(48, 48, 52)); // koyu tuval: görüntü öne çıksın

    if (image_.isNull()) {
        p.setPen(QColor(190, 190, 195));
        p.drawText(rect().adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap, placeholder_);
        return;
    }

    // En-boy oranını koruyarak sığdır; küçük görüntüleri en fazla 4 kat büyüt.
    QSize target = image_.size().scaled(size() - QSize(12, 12), Qt::KeepAspectRatio);
    if (target.width() > image_.width() * 4) target = image_.size() * 4;
    if (target.isEmpty()) return;
    const QRect area(QPoint((width() - target.width()) / 2, (height() - target.height()) / 2), target);

    const qreal dpr = devicePixelRatioF();
    const QSize deviceSize = (QSizeF(target) * dpr).toSize();
    if (cache_.isNull() || cache_.size() != deviceSize) {
        // Küçültürken yumuşak, büyütürken keskin (pikseller görünsün)
        const auto mode = deviceSize.width() < image_.width() ? Qt::SmoothTransformation : Qt::FastTransformation;
        cache_ = QPixmap::fromImage(image_.scaled(deviceSize, Qt::IgnoreAspectRatio, mode));
        cache_.setDevicePixelRatio(dpr);
    }
    p.drawPixmap(area.topLeft(), cache_);

    // Sol altta boyut etiketi
    const QString info = QStringLiteral("%1 × %2").arg(image_.width()).arg(image_.height());
    const QFontMetrics fm(font());
    const QRect label(area.left() + 6, area.bottom() - fm.height() - 8, fm.horizontalAdvance(info) + 12, fm.height() + 4);
    p.fillRect(label, QColor(0, 0, 0, 150));
    p.setPen(Qt::white);
    p.drawText(label, Qt::AlignCenter, info);
}
