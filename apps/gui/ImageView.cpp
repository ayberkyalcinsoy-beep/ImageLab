#include "ImageView.hpp"

#include "Theme.hpp"

#include <QCursor>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kDividerGrab = 12.0; // çizgiyi tutmak için iki yanda bu kadar piksel

} // namespace

ImageView::ImageView(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(true);                // imleç altındaki piksel için
    setAttribute(Qt::WA_OpaquePaintEvent); // her boyamada bütün alan doldurulur
}

void ImageView::setImage(const QImage& image) {
    if (image.cacheKey() == base_.image.cacheKey()) return; // aynı veri: önbellek geçerli
    base_ = Layer{image, {}, {}};
    changed();
}

void ImageView::setCompareImage(const QImage& image) {
    if (image.cacheKey() == compare_.image.cacheKey()) return;
    compare_ = Layer{image, {}, {}};
    changed();
}

void ImageView::setDisplay(Display display) {
    if (display == display_) return;
    display_ = display;
    changed();
}

void ImageView::setPlaceholder(const QString& text) {
    placeholder_ = text;
    update();
}

void ImageView::setFitMargins(const QMargins& margins) {
    fitMargins_ = margins;
    changed();
}

void ImageView::setSplit(double fraction) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    if (std::abs(fraction - split_) < 1e-9) return;
    split_ = fraction;
    update();
    emit splitChanged(split_);
}

bool ImageView::isSplitShown() const noexcept {
    return display_ == Display::Split && !base_.image.isNull() && !compare_.image.isNull();
}

const QImage& ImageView::shownImage() const noexcept {
    return shownLayer().image;
}

const ImageView::Layer& ImageView::shownLayer() const noexcept {
    return display_ == Display::Compare && !compare_.image.isNull() ? compare_ : base_;
}

void ImageView::changed() {
    clampCenter();
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
    notifyZoom();
}

// ---------------------------------------------------------------- ölçek ve konum

QRectF ImageView::frame() const {
    const QRectF all(rect());
    const QRectF inner = all.marginsRemoved(QMarginsF(fitMargins_));
    return inner.width() >= 40.0 && inner.height() >= 40.0 ? inner : all;
}

double ImageView::fitScale() const {
    const QImage& img = shownLayer().image;
    if (img.isNull()) return 1.0;
    const QRectF f = frame();
    const double s = std::min(f.width() / img.width(), f.height() / img.height());
    return std::clamp(s, 1e-4, 4.0); // küçük görüntüyü en fazla 4 kat büyüt
}

double ImageView::scale() const {
    return isFit() ? fitScale() : zoom_ / devicePixelRatioF();
}

double ImageView::effectiveZoom() const {
    return scale() * devicePixelRatioF();
}

QRectF ImageView::imageRect() const {
    const QImage& img = shownLayer().image;
    const double s = scale();
    const QSizeF size(img.width() * s, img.height() * s);
    const QPointF c = isFit() ? QPointF(0.5, 0.5) : center_;
    const QPointF middle = frame().center();
    // Sol üst köşe tam piksele: kenarlar bulanıklaşmasın
    return {QPointF(std::round(middle.x() - c.x() * size.width()), std::round(middle.y() - c.y() * size.height())),
            size};
}

QRectF ImageView::visibleRect() const {
    return imageRect().intersected(QRectF(rect()));
}

bool ImageView::canPan() const {
    if (shownLayer().image.isNull() || isFit()) return false;
    const QRectF r = imageRect();
    const QRectF f = frame();
    return r.width() > f.width() + 0.5 || r.height() > f.height() + 0.5;
}

void ImageView::clampCenter() {
    const QImage& img = shownLayer().image;
    if (img.isNull() || isFit()) {
        center_ = {0.5, 0.5};
        return;
    }
    const double s = scale();
    const QRectF f = frame();
    // Görüntü alandan küçükse ortala; büyükse kenarı alanın içine girmesin.
    const auto axis = [](double c, double view, double extent) {
        if (extent <= view) return 0.5;
        const double half = view / (2.0 * extent);
        return std::clamp(c, half, 1.0 - half);
    };
    center_ = {axis(center_.x(), f.width(), img.width() * s), axis(center_.y(), f.height(), img.height() * s)};
}

void ImageView::setView(double zoom, QPointF center) {
    zoom_ = zoom <= 0.0 ? 0.0 : std::clamp(zoom, kMinZoom, kMaxZoom);
    center_ = center;
    changed();
}

void ImageView::zoomAt(double zoom, QPointF anchor) {
    const QImage& img = shownLayer().image;
    if (img.isNull()) return;
    zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
    if (std::abs(zoom - 1.0) < 0.03) zoom = 1.0; // %100'e yapış
    const QRectF before = imageRect();
    const QPointF u((anchor.x() - before.left()) / before.width(), (anchor.y() - before.top()) / before.height());
    zoom_ = zoom;
    const double s = scale();
    const QPointF middle = frame().center();
    // anchor'ın altındaki görüntü noktası (u) yerinde kalsın: ortadaki nokta buna göre kayar.
    center_ = {(middle.x() - anchor.x()) / (img.width() * s) + u.x(), (middle.y() - anchor.y()) / (img.height() * s) + u.y()};
    changed();
    emit viewChanged(zoom_, center_);
}

void ImageView::zoomIn() {
    zoomAt(effectiveZoom() * kZoomStep, frame().center());
}

void ImageView::zoomOut() {
    zoomAt(effectiveZoom() / kZoomStep, frame().center());
}

void ImageView::actualSize() {
    zoomAt(1.0, frame().center());
}

void ImageView::fitToWindow() {
    zoom_ = 0.0;
    center_ = {0.5, 0.5};
    changed();
    emit viewChanged(zoom_, center_);
}

void ImageView::notifyZoom() {
    const double z = effectiveZoom();
    if (std::abs(z - reportedZoom_) < 1e-9) return;
    reportedZoom_ = z;
    emit zoomLevelChanged(z);
}

// ---------------------------------------------------------------- bölme çizgisi

double ImageView::dividerX() const {
    const QRectF v = visibleRect();
    return v.left() + split_ * v.width();
}

bool ImageView::grabsDivider(QPointF position) const {
    if (!isSplitShown()) return false;
    const QRectF v = visibleRect();
    if (!v.adjusted(-kDividerGrab, 0, kDividerGrab, 0).contains(position)) return false;
    // Kaydırılacak bir şey yoksa sürüklemek her yerde çizgiyi taşır.
    return std::abs(position.x() - dividerX()) <= kDividerGrab || !canPan();
}

void ImageView::setSplitAt(double x) {
    const QRectF v = visibleRect();
    if (v.width() > 0.0) setSplit((x - v.left()) / v.width());
}

// ---------------------------------------------------------------- olaylar

void ImageView::resizeEvent(QResizeEvent*) {
    clampCenter();
    updateCursor(mapFromGlobal(QCursor::pos()));
    notifyZoom();
}

void ImageView::wheelEvent(QWheelEvent* event) {
    const double notches = event->angleDelta().y() / 120.0;
    if (shownLayer().image.isNull() || notches == 0.0) {
        event->ignore();
        return;
    }
    zoomAt(effectiveZoom() * std::pow(kZoomStep, notches), event->position());
    event->accept();
}

void ImageView::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const QPointF pos = event->position();
        if (grabsDivider(pos)) {
            drag_ = Drag::Split;
            setSplitAt(pos.x());
            updateCursor(pos);
            event->accept();
            return;
        }
        if (canPan()) {
            drag_ = Drag::Pan;
            dragStart_ = pos;
            dragCenter_ = center_;
            updateCursor(pos);
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void ImageView::mouseMoveEvent(QMouseEvent* event) {
    const QPointF pos = event->position();
    if (drag_ == Drag::Split) {
        setSplitAt(pos.x());
    } else if (drag_ == Drag::Pan) {
        const QImage& img = shownLayer().image;
        const QPointF delta = pos - dragStart_;
        const double s = scale();
        center_ = dragCenter_ - QPointF(delta.x() / (img.width() * s), delta.y() / (img.height() * s));
        clampCenter();
        update();
        emit viewChanged(zoom_, center_);
    } else {
        updateCursor(pos);
    }
    reportHover(pos);
}

void ImageView::mouseReleaseEvent(QMouseEvent* event) {
    if (drag_ != Drag::None && event->button() == Qt::LeftButton) {
        drag_ = Drag::None;
        updateCursor(event->position());
    }
    QWidget::mouseReleaseEvent(event);
}

void ImageView::mouseDoubleClickEvent(QMouseEvent* event) {
    if (shownLayer().image.isNull() || event->button() != Qt::LeftButton) return;
    drag_ = Drag::None;
    if (isFit())
        zoomAt(1.0, event->position()); // tıklanan yer yerinde kalarak %100
    else
        fitToWindow();
}

void ImageView::leaveEvent(QEvent*) {
    if (hovering_) {
        hovering_ = false;
        emit hovered(QPointF(-1.0, -1.0));
    }
}

void ImageView::reportHover(QPointF position) {
    if (shownLayer().image.isNull()) return;
    const QRectF r = imageRect();
    if (r.contains(position)) {
        hovering_ = true;
        emit hovered(QPointF((position.x() - r.left()) / r.width(), (position.y() - r.top()) / r.height()));
    } else if (hovering_) {
        hovering_ = false;
        emit hovered(QPointF(-1.0, -1.0));
    }
}

void ImageView::updateCursor(QPointF position) {
    if (drag_ == Drag::Split || (drag_ == Drag::None && grabsDivider(position)))
        setCursor(Qt::SplitHCursor);
    else if (drag_ == Drag::Pan)
        setCursor(Qt::ClosedHandCursor);
    else if (canPan())
        setCursor(Qt::OpenHandCursor);
    else
        unsetCursor();
}

// ---------------------------------------------------------------- çizim

void ImageView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor::fromRgba(theme::kCanvas));

    if (shownLayer().image.isNull()) {
        p.setPen(QColor::fromRgba(theme::kMuted));
        p.drawText(frame().adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap, placeholder_);
        return;
    }

    const QRectF area = imageRect();
    if (area.width() < 1.0 || area.height() < 1.0) return;
    const QRectF visible = area.intersected(QRectF(rect()));
    if (isSplitShown()) {
        const double x = dividerX();
        drawLayer(p, base_, area, QRectF(visible.topLeft(), QPointF(x, visible.bottom())));
        drawLayer(p, compare_, area, QRectF(QPointF(x, visible.top()), visible.bottomRight()));
    } else {
        drawLayer(p, display_ == Display::Compare && !compare_.image.isNull() ? compare_ : base_, area, visible);
    }
    // İnce çerçeve: koyu görüntünün kenarı zeminden ayrılsın.
    p.setPen(QPen(QColor::fromRgba(theme::kLine), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(area.adjusted(-0.5, -0.5, 0.5, 0.5));
    if (isSplitShown()) drawSplit(p, visible);
}

void ImageView::drawLayer(QPainter& painter, Layer& layer, const QRectF& area, const QRectF& clip) {
    if (layer.image.isNull() || clip.width() <= 0.0 || clip.height() <= 0.0) return;
    const qreal dpr = devicePixelRatioF();
    const double device = scale() * dpr; // cihaz pikseli / görüntü pikseli
    painter.save();
    painter.setClipRect(clip);
    if (isFit() || device < 1.0) {
        // Sığdırma ya da küçültme: bütün görüntünün ölçeklenmiş kopyası önbellekte, kaydırmak ucuz.
        const QSize deviceSize = (area.size() * dpr).toSize();
        if (layer.scaled.isNull() || layer.scaled.size() != deviceSize) {
            const auto mode = device < 1.0 ? Qt::SmoothTransformation : Qt::FastTransformation; // büyütmede keskin
            layer.scaled = QPixmap::fromImage(layer.image.scaled(deviceSize, Qt::IgnoreAspectRatio, mode));
            layer.scaled.setDevicePixelRatio(dpr);
        }
        painter.drawPixmap(area.topLeft(), layer.scaled);
    } else {
        // Büyütme: yalnızca görünen parça çizilir, pikseller keskin kalır (yumuşatma yok).
        if (layer.full.isNull()) layer.full = QPixmap::fromImage(layer.image);
        const QRectF part = area.intersected(clip);
        const double fx = layer.image.width() / area.width();
        const double fy = layer.image.height() / area.height();
        const QRectF source((part.left() - area.left()) * fx, (part.top() - area.top()) * fy, part.width() * fx,
                            part.height() * fy);
        painter.drawPixmap(part, layer.full, source);
    }
    painter.restore();
}

void ImageView::drawSplit(QPainter& painter, const QRectF& visible) {
    const double x = dividerX();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(QRectF(x - 1.0, visible.top(), 2.0, visible.height()), Qt::white);

    // Tutamak: beyaz daire, içinde iki yönlü ok
    const QPointF c(x, visible.center().y());
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 90));
    painter.drawEllipse(c + QPointF(0.0, 1.5), 17.5, 17.5);
    painter.setBrush(Qt::white);
    painter.drawEllipse(c, 16.0, 16.0);
    theme::drawIcon(painter, theme::Icon::ArrowsLeftRight, QRectF(c.x() - 9.0, c.y() - 9.0, 18.0, 18.0),
                    QColor(0x11, 0x11, 0x11));

    // "Önce" ve "Sonra" etiketleri
    QFont font = this->font();
    font.setWeight(QFont::Medium);
    painter.setFont(font);
    const QFontMetricsF fm(font);
    const auto chip = [&](const QString& text, bool right) {
        const double w = fm.horizontalAdvance(text) + 16.0;
        const double h = fm.height() + 6.0;
        const QRectF box(right ? visible.right() - 10.0 - w : visible.left() + 10.0, visible.top() + 10.0, w, h);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 179));
        painter.drawRoundedRect(box, 6.0, 6.0);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, text);
    };
    chip(tr("Önce"), false);
    chip(tr("Sonra"), true);
    painter.restore();
}
