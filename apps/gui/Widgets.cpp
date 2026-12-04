#include "Widgets.hpp"

#include "Theme.hpp"

#include <QApplication>
#include <QFocusEvent>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kHandleRadius = 7.0;

bool keyboardReason(Qt::FocusReason reason) {
    return reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason || reason == Qt::ShortcutFocusReason;
}

} // namespace

// ---------------------------------------------------------------- ParamSlider

ParamSlider::ParamSlider(QWidget* parent) : QSlider(Qt::Horizontal, parent) {
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ParamSlider::setOrigin(std::optional<int> value) {
    origin_ = value;
    update();
}

bool ParamSlider::isBipolar() const {
    return origin_.has_value() && *origin_ > minimum() && *origin_ < maximum();
}

QSize ParamSlider::sizeHint() const {
    return {160, 20};
}

QSize ParamSlider::minimumSizeHint() const {
    return {60, 20};
}

double ParamSlider::xFor(int value) const {
    const double span = std::max(1.0, width() - 2.0 * kHandleRadius);
    const int range = maximum() - minimum();
    const double t = range > 0 ? static_cast<double>(std::clamp(value, minimum(), maximum()) - minimum()) / range : 0.0;
    return kHandleRadius + t * span;
}

int ParamSlider::valueAt(double x) const {
    const double span = std::max(1.0, width() - 2.0 * kHandleRadius);
    const double t = std::clamp((x - kHandleRadius) / span, 0.0, 1.0);
    return minimum() + static_cast<int>(std::lround(t * (maximum() - minimum())));
}

void ParamSlider::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double cy = height() / 2.0;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor::fromRgba(theme::kTrack));
    p.drawRoundedRect(QRectF(kHandleRadius, cy - 2.0, width() - 2.0 * kHandleRadius, 4.0), 2.0, 2.0);

    const double x = xFor(value());
    const double x0 = xFor(isBipolar() ? *origin_ : minimum());
    p.setBrush(QColor::fromRgba(isEnabled() ? theme::kAccent : theme::kDisabled));
    p.drawRoundedRect(QRectF(std::min(x0, x), cy - 2.0, std::abs(x - x0), 4.0), 2.0, 2.0);
    if (isBipolar()) {
        p.setBrush(QColor::fromRgba(theme::kFaint));
        p.drawRect(QRectF(x0 - 0.5, cy - 5.0, 1.0, 10.0));
    }

    const double r = isSliderDown() ? kHandleRadius + 1.0 : kHandleRadius;
    if (hasFocus() && property("keyboardFocus").toBool()) {
        p.setPen(QPen(QColor::fromRgba(theme::kFocus), 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(x, cy), r + 2.5, r + 2.5);
    }
    p.setPen(QPen(QColor(0, 0, 0, 150), 1.0));
    p.setBrush(isEnabled() ? QColor(0xf4, 0xf4, 0xf4) : QColor(0x8a, 0x8a, 0x8a));
    p.drawEllipse(QPointF(x, cy), r, r);
}

void ParamSlider::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        QSlider::mousePressEvent(event);
        return;
    }
    setProperty("keyboardFocus", false);
    setSliderDown(true);
    setValue(valueAt(event->position().x())); // tıklanan yere atla, sürükleyerek devam et
    event->accept();
}

void ParamSlider::mouseMoveEvent(QMouseEvent* event) {
    if (isSliderDown()) {
        setValue(valueAt(event->position().x()));
        event->accept();
        return;
    }
    QSlider::mouseMoveEvent(event);
}

void ParamSlider::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && isSliderDown()) {
        setSliderDown(false);
        update();
        event->accept();
        return;
    }
    QSlider::mouseReleaseEvent(event);
}

// ---------------------------------------------------------------- Switch

Switch::Switch(const QString& text, QWidget* parent) : QCheckBox(text, parent) {
    setFocusPolicy(Qt::TabFocus); // fareyle tıklayınca odak halkası çıkmasın
    setCursor(Qt::PointingHandCursor);
}

QSize Switch::sizeHint() const {
    const QFontMetrics fm(font());
    const int textWidth = text().isEmpty() ? 0 : 10 + fm.horizontalAdvance(text());
    return {34 + textWidth + 4, std::max(24, fm.height() + 4)};
}

bool Switch::hitButton(const QPoint& pos) const {
    return rect().contains(pos);
}

void Switch::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF pill(1, (height() - 20) / 2.0, 34, 20);
    QColor track = isChecked() ? QColor::fromRgba(theme::kAccent) : QColor(0x3a, 0x3a, 0x3a);
    if (!isEnabled()) track = QColor(0x2a, 0x2a, 0x2a);
    p.setPen(Qt::NoPen);
    p.setBrush(track);
    p.drawRoundedRect(pill, 10, 10);
    if (hasFocus()) {
        p.setPen(QPen(QColor::fromRgba(theme::kFocus), 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(pill.adjusted(-1.5, -1.5, 1.5, 1.5), 11.5, 11.5);
    }
    const double knobX = isChecked() ? pill.right() - 18.0 : pill.left() + 2.0;
    p.setPen(Qt::NoPen);
    p.setBrush(isEnabled() ? QColor(Qt::white) : QColor(0x8a, 0x8a, 0x8a));
    p.drawEllipse(QRectF(knobX, pill.top() + 2.0, 16.0, 16.0));
    if (!text().isEmpty()) {
        p.setPen(QColor::fromRgba(isEnabled() ? theme::kText : theme::kDisabled));
        p.drawText(QRectF(pill.right() + 10.0, 0, width() - pill.right() - 10.0, height()),
                   Qt::AlignVCenter | Qt::AlignLeft, text());
    }
}

// ---------------------------------------------------------------- BusyBar

BusyBar::BusyBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(2);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    animation_.setStartValue(0.0);
    animation_.setEndValue(1.0);
    animation_.setDuration(1100);
    animation_.setLoopCount(-1);
    animation_.setEasingCurve(QEasingCurve::InOutQuad);
    connect(&animation_, &QVariantAnimation::valueChanged, this, [this] { update(); });
    hide();
}

void BusyBar::setRunning(bool on) {
    if (on) {
        show();
        raise();
        if (animation_.state() != QAbstractAnimation::Running) animation_.start();
    } else {
        animation_.stop();
        hide();
    }
}

void BusyBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(0x2a, 0x2a, 0x2a));
    const double segment = width() * 0.4;
    const double t = animation_.currentValue().toDouble();
    p.fillRect(QRectF(-segment + (width() + segment) * t, 0, segment, height()), QColor::fromRgba(theme::kAccent));
}

// ---------------------------------------------------------------- WheelGuard

void WheelGuard::install(QWidget* widget) {
    static auto* guard = new WheelGuard(qApp);
    widget->setFocusPolicy(Qt::StrongFocus);
    widget->installEventFilter(guard);
}

bool WheelGuard::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::FocusIn) {
        // Kaydırıcının odak halkası yalnızca klavyeyle gelindiğinde görünür.
        watched->setProperty("keyboardFocus", keyboardReason(static_cast<QFocusEvent*>(event)->reason()));
        return false;
    }
    if (event->type() != QEvent::Wheel) return false;
    const auto* widget = qobject_cast<QWidget*>(watched);
    if (widget == nullptr || widget->hasFocus()) return false;
    // Odakta değil: değeri değiştirme. Olay "kabul edilmedi" olarak kalır; Qt onu üstteki bileşene
    // (kaydırma alanına) iletir, panel kaydırılmaya devam eder.
    event->ignore();
    return true;
}
