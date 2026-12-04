#include "Theme.hpp"

#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QWidget>

#include <algorithm>

namespace theme {

QColor mix(QRgb a, QRgb b, double t) {
    const auto lerp = [t](int x, int y) { return static_cast<int>(x + (y - x) * t + 0.5); };
    return {lerp(qRed(a), qRed(b)), lerp(qGreen(a), qGreen(b)), lerp(qBlue(a), qBlue(b))};
}

// ---------------------------------------------------------------- simgeler

namespace {

// 24 × 24 birimlik çizgi çizimleri (yuvarlak uçlu, 1,8 birim kalınlık).
QPainterPath iconPath(Icon which) {
    QPainterPath p;
    switch (which) {
    case Icon::Open:
        p.moveTo(3.5, 6);
        p.lineTo(9, 6);
        p.lineTo(11, 8.5);
        p.lineTo(20.5, 8.5);
        p.lineTo(20.5, 19);
        p.lineTo(3.5, 19);
        p.closeSubpath();
        break;
    case Icon::Save:
        p.moveTo(12, 4);
        p.lineTo(12, 15);
        p.moveTo(7, 10);
        p.lineTo(12, 15);
        p.lineTo(17, 10);
        p.moveTo(5, 20);
        p.lineTo(19, 20);
        break;
    case Icon::Undo:
        p.moveTo(9, 14);
        p.lineTo(4, 9);
        p.lineTo(9, 4);
        p.moveTo(4, 9);
        p.lineTo(15, 9);
        p.arcTo(QRectF(10, 9, 10, 10), 90, -180);
        p.lineTo(12, 19);
        break;
    case Icon::Redo:
        p.moveTo(15, 14);
        p.lineTo(20, 9);
        p.lineTo(15, 4);
        p.moveTo(20, 9);
        p.lineTo(9, 9);
        p.arcTo(QRectF(4, 9, 10, 10), 90, 180);
        p.lineTo(12, 19);
        break;
    case Icon::Search:
        p.addEllipse(QPointF(11, 11), 7, 7);
        p.moveTo(20, 20);
        p.lineTo(16.2, 16.2);
        break;
    case Icon::Split:
        p.addRoundedRect(QRectF(3, 5, 18, 14), 2, 2);
        p.moveTo(12, 3);
        p.lineTo(12, 21);
        break;
    case Icon::Side:
        p.addRoundedRect(QRectF(3, 5, 8, 14), 1.5, 1.5);
        p.addRoundedRect(QRectF(13, 5, 8, 14), 1.5, 1.5);
        break;
    case Icon::Single:
        p.addRoundedRect(QRectF(3, 5, 18, 14), 2, 2);
        p.moveTo(3, 16);
        p.lineTo(8, 11);
        p.lineTo(12, 15);
        p.lineTo(15, 12);
        p.lineTo(20.5, 17.5);
        break;
    case Icon::ZoomIn:
        p.moveTo(12, 5);
        p.lineTo(12, 19);
        [[fallthrough]];
    case Icon::ZoomOut:
        p.moveTo(5, 12);
        p.lineTo(19, 12);
        break;
    case Icon::Fit:
        p.moveTo(4, 9);
        p.lineTo(4, 5);
        p.lineTo(8, 5);
        p.moveTo(16, 5);
        p.lineTo(20, 5);
        p.lineTo(20, 9);
        p.moveTo(4, 15);
        p.lineTo(4, 19);
        p.lineTo(8, 19);
        p.moveTo(16, 19);
        p.lineTo(20, 19);
        p.lineTo(20, 15);
        break;
    case Icon::Check:
        p.moveTo(5, 12);
        p.lineTo(10, 17);
        p.lineTo(19, 7);
        break;
    case Icon::RecipeLoad:
    case Icon::RecipeSave:
        p.moveTo(14, 3);
        p.lineTo(6, 3);
        p.lineTo(6, 21);
        p.lineTo(18, 21);
        p.lineTo(18, 7);
        p.closeSubpath();
        p.moveTo(14, 3);
        p.lineTo(14, 7);
        p.lineTo(18, 7);
        if (which == Icon::RecipeLoad) {
            p.moveTo(12, 11);
            p.lineTo(12, 17);
            p.moveTo(9, 14);
            p.lineTo(12, 17);
            p.lineTo(15, 14);
        } else {
            p.moveTo(9, 13);
            p.lineTo(15, 13);
            p.moveTo(9, 17);
            p.lineTo(13, 17);
        }
        break;
    case Icon::ChevronRight:
        p.moveTo(9, 6);
        p.lineTo(15, 12);
        p.lineTo(9, 18);
        break;
    case Icon::ChevronDown:
        p.moveTo(6, 9);
        p.lineTo(12, 15);
        p.lineTo(18, 9);
        break;
    case Icon::Image:
        p.addRoundedRect(QRectF(3, 4, 18, 16), 2, 2);
        p.moveTo(3, 16);
        p.lineTo(8, 11);
        p.lineTo(12, 15);
        p.lineTo(14, 13);
        p.lineTo(20, 19);
        p.addEllipse(QPointF(15.5, 8.5), 1.5, 1.5);
        break;
    case Icon::ArrowsLeftRight:
        p.moveTo(9, 7);
        p.lineTo(4, 12);
        p.lineTo(9, 17);
        p.moveTo(15, 7);
        p.lineTo(20, 12);
        p.lineTo(15, 17);
        break;
    case Icon::Warning:
        p.moveTo(12, 3.5);
        p.lineTo(21.5, 20);
        p.lineTo(2.5, 20);
        p.closeSubpath();
        p.moveTo(12, 10);
        p.lineTo(12, 14);
        p.moveTo(12, 17);
        p.lineTo(12, 17.2); // yuvarlak uçla nokta
        break;
    }
    return p;
}

class StrokeIconEngine final : public QIconEngine {
public:
    StrokeIconEngine(Icon which, QRgb normal, QRgb active) : which_(which), normal_(normal), active_(active) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        QRgb c = normal_;
        if (mode == QIcon::Disabled)
            c = kDisabled;
        else if (mode == QIcon::Active || mode == QIcon::Selected || state == QIcon::On)
            c = active_;
        drawIcon(*painter, which_, QRectF(rect), QColor::fromRgba(c));
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        QPixmap pm(size * scale);
        pm.setDevicePixelRatio(scale);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(0, 0), size), mode, state);
        return pm;
    }

    [[nodiscard]] QIconEngine* clone() const override { return new StrokeIconEngine(*this); }

private:
    Icon which_;
    QRgb normal_;
    QRgb active_;
};

} // namespace

void drawIcon(QPainter& painter, Icon which, const QRectF& box, const QColor& color) {
    const double side = std::min(box.width(), box.height());
    if (side <= 0.0) return;
    const double s = side / 24.0;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(box.center().x() - side / 2.0, box.center().y() - side / 2.0);
    painter.scale(s, s);
    // Küçük boyutlarda çizgi incelip kaybolmasın: en az ~1,2 cihaz pikseli.
    QPen pen(color, std::max(1.8, 1.25 / s), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(iconPath(which));
    painter.restore();
}

QIcon icon(Icon which, QRgb normal, QRgb active) {
    return QIcon(new StrokeIconEngine(which, normal, active));
}

QPixmap logo(int size, qreal devicePixelRatio) {
    QPixmap pm(QSize(size, size) * devicePixelRatio);
    pm.setDevicePixelRatio(devicePixelRatio);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const double u = size / 24.0;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor::fromRgba(kAccent));
    p.drawRoundedRect(QRectF(0, 0, size, size), 6 * u, 6 * u);
    p.setPen(QPen(Qt::white, 1.8 * u));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(12 * u, 12 * u), 6 * u, 6 * u);
    QPainterPath half;
    half.moveTo(12 * u, 6 * u);
    half.arcTo(QRectF(6 * u, 6 * u, 12 * u, 12 * u), 90, -180);
    half.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPath(half);
    return pm;
}

QIcon appIcon() {
    QIcon icon;
    for (const int size : {16, 20, 24, 32, 40, 48, 64, 128, 256}) icon.addPixmap(logo(size, 1.0));
    return icon;
}

// ---------------------------------------------------------------- yazı tipi

QFont uiFont() {
    QFont f;
    f.setFamilies({QStringLiteral("Segoe UI Variable Text"), QStringLiteral("Segoe UI"), QStringLiteral("Inter")});
    f.setPixelSize(13);
    f.setStyleHint(QFont::SansSerif);
    return f;
}

QFont monoFont() {
    QFont f;
    f.setFamilies({QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"), QStringLiteral("Courier New")});
    f.setPixelSize(12);
    f.setStyleHint(QFont::Monospace);
    return f;
}

// ---------------------------------------------------------------- palet ve stil sayfası

QString styleSheet() {
    // Ölçüler 4 px ızgarasında; köşeler 6 (alan), 7–8 (düğme), 10 (kart), 16 (bırakma alanı).
    return QStringLiteral(R"(
QMainWindow { background: #181818; }
QMainWindow::separator { background: #2c2c2c; width: 1px; height: 1px; }
QToolTip { background: #1f1f1f; color: #ececec; border: 1px solid #353535; padding: 4px 6px; }

QWidget#header { background: #181818; border-bottom: 1px solid #2c2c2c; }
QMenuBar { background: transparent; color: #cfcfcf; }
QMenuBar::item { padding: 6px 10px; border-radius: 6px; background: transparent; }
QMenuBar::item:selected { background: #262626; color: #ffffff; }
QMenuBar::item:pressed { background: #303030; color: #ffffff; }
QMenu { background: #1f1f1f; color: #ececec; border: 1px solid #353535; padding: 4px; }
QMenu::item { padding: 6px 28px 6px 28px; border-radius: 5px; }
QMenu::item:selected { background: #2f6be0; color: #ffffff; }
QMenu::item:disabled { color: #6b6b6b; background: transparent; }
QMenu::separator { height: 1px; background: #2c2c2c; margin: 4px 6px; }
QMenu::indicator { width: 14px; height: 14px; left: 8px; }

QToolButton { color: #ececec; background: transparent; border: 0; border-radius: 6px; padding: 5px 8px; }
QToolButton:hover { background: #262626; }
QToolButton:pressed { background: #303030; }
QToolButton:disabled { color: #6b6b6b; background: transparent; }
QToolButton::menu-indicator { image: none; width: 0; }
QToolButton[variant="outline"] { background: #202020; border: 1px solid #353535; border-radius: 7px; padding: 5px 12px; }
QToolButton[variant="outline"]:hover { background: #262626; }
QToolButton[variant="primary"] { background: #2f6be0; color: #ffffff; border-radius: 7px; padding: 5px 14px; font-weight: 600; }
QToolButton[variant="primary"]:hover { background: #3b77ec; }
QToolButton[variant="primary"]:pressed { background: #2758bd; }
QToolButton[variant="primary"]:disabled { background: #262626; color: #6b6b6b; }
QToolButton[variant="chip"] { background: rgba(0, 0, 0, 180); color: #ffffff; border-radius: 6px; padding: 4px 10px; }
QToolButton[variant="chip"]:pressed { background: rgba(0, 0, 0, 230); }

QPushButton { color: #ececec; background: #202020; border: 1px solid #353535; border-radius: 7px; padding: 6px 12px; }
QPushButton:hover { background: #262626; }
QPushButton:pressed { background: #303030; }
QPushButton:focus { border-color: #7aa7ff; }
QPushButton:disabled { color: #6b6b6b; background: #1b1b1b; border-color: #2c2c2c; }
QPushButton[variant="primary"] { color: #ffffff; background: #2f6be0; border-color: #2f6be0; font-weight: 600; }
QPushButton[variant="primary"]:hover { background: #3b77ec; border-color: #3b77ec; }
QPushButton[variant="primary"]:pressed { background: #2758bd; border-color: #2758bd; }
QPushButton[variant="primary"]:focus { border-color: #9bbcff; }
QPushButton[variant="primary"]:disabled { color: #6b6b6b; background: #262626; border-color: #262626; }
QPushButton[variant="row"] { background: transparent; border: 0; border-radius: 7px; padding: 0; text-align: left; }
QPushButton[variant="row"]:hover { background: #262626; }
QPushButton[variant="row"]:focus { border: 1px solid #7aa7ff; }

QLineEdit { background: #111111; color: #ececec; border: 1px solid #353535; border-radius: 8px; padding: 6px 8px; selection-background-color: #2f6be0; }
QLineEdit:focus { border-color: #2f6be0; }
QAbstractSpinBox { background: #151515; color: #ececec; border: 1px solid #353535; border-radius: 6px; padding: 3px 8px; selection-background-color: #2f6be0; }
QAbstractSpinBox:focus { border-color: #2f6be0; }
QAbstractSpinBox:disabled { color: #6b6b6b; }
QComboBox { background: #151515; color: #ececec; border: 1px solid #353535; border-radius: 6px; padding: 4px 8px; }
QComboBox:hover { border-color: #444444; }
QComboBox:focus { border-color: #2f6be0; }
QComboBox QAbstractItemView { background: #1f1f1f; color: #ececec; border: 1px solid #353535; selection-background-color: #2f6be0; selection-color: #ffffff; outline: 0; }
QCheckBox { color: #ececec; spacing: 8px; }
QCheckBox:disabled { color: #6b6b6b; }

QScrollArea { background: transparent; border: 0; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: #3a3a3a; min-height: 28px; border-radius: 3px; margin: 2px; }
QScrollBar::handle:vertical:hover { background: #4a4a4a; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; }
QScrollBar::handle:horizontal { background: #3a3a3a; min-width: 28px; border-radius: 3px; margin: 2px; }
QScrollBar::handle:horizontal:hover { background: #4a4a4a; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: 0; background: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: none; }
QTreeView, QListView { background: transparent; border: 0; outline: 0; }
QTreeView::item, QTreeView::item:hover, QTreeView::item:selected,
QListView::item, QListView::item:hover, QListView::item:selected { background: transparent; border: 0; }
QTreeView::branch { background: transparent; border: 0; image: none; }

QWidget#sidePanel, QWidget#inspectorBody { background: #181818; }
QWidget#canvas, QWidget#sidePage { background: #101010; }
QFrame#card { background: #1f1f1f; border: 1px solid #2c2c2c; border-radius: 10px; }
QFrame#cardFooter { background: transparent; border: 0; border-top: 1px solid #2c2c2c; }
QLabel[role="appName"] { font-size: 14px; font-weight: 600; }
QLabel[role="docName"] { font-weight: 500; }
QLabel[role="cardTitle"] { font-weight: 600; }
QLabel[role="filterTitle"] { font-size: 15px; font-weight: 600; }
QLabel[role="heading"] { font-size: 22px; font-weight: 600; }
QLabel[role="muted"] { color: #a3a3a3; }
QLabel[role="faint"] { color: #8f8f8f; }
QLabel[role="caption"] { color: #ececec; font-weight: 600; }
QLabel[role="zoom"] { font-weight: 500; }
QLabel[role="kbdHint"] { background: transparent; color: #8f8f8f; border: 1px solid #353535; border-radius: 4px; padding: 0 5px; font-size: 12px; }
QToolButton[variant="icon"] { color: #c8c8c8; padding: 5px; }
QToolButton[variant="toggle"] { color: #a3a3a3; border: 1px solid #353535; border-radius: 6px; padding: 3px 8px; }
QToolButton[variant="toggle"]:checked { color: #ffffff; background: #303030; }
QToolButton[variant="link"] { color: #8f8f8f; padding: 2px 6px; }
QToolButton[variant="link"]:hover { color: #ececec; background: transparent; }
QLabel[role="chip"] { background: #2a2a2a; color: #c8c8c8; border-radius: 9px; padding: 1px 8px; font-size: 12px; }
QLabel[role="canvasChip"] { background: rgba(0, 0, 0, 180); color: #ffffff; border-radius: 6px; padding: 4px 10px; }
QLabel[role="kbd"] { background: #1b1b1b; color: #d4d4d4; border: 1px solid #3a3a3a; border-bottom: 2px solid #3a3a3a; border-radius: 5px; padding: 1px 6px; font-size: 12px; }
QFrame[role="vline"] { background: #353535; border: 0; }
QFrame#segmented { background: #151515; border-radius: 8px; }
QFrame#segmented QToolButton { color: #a3a3a3; padding: 4px 10px; border-radius: 6px; }
QFrame#segmented QToolButton:hover { color: #ffffff; background: #1f1f1f; }
QFrame#segmented QToolButton:checked { color: #ffffff; background: #303030; }
QFrame#segmented QToolButton:disabled { color: #5a5a5a; background: transparent; }
QFrame#segmented[size="small"] { border-radius: 7px; }
QFrame#segmented[size="small"] QToolButton { padding: 3px 8px; border-radius: 5px; }
QFrame#floatingBar { background: #1f1f1f; border: 1px solid #353535; border-radius: 10px; }
QFrame#statusChip { background: rgba(0, 0, 0, 180); border-radius: 6px; }
QFrame#statusChip QLabel { background: transparent; color: #ffffff; }
QFrame#statusChip QLabel[role="kbd"] { background: #1b1b1b; color: #d4d4d4; }
QFrame#errorBanner { background: #2a1717; border: 1px solid #5c2b2b; border-radius: 8px; }
QFrame#errorBanner QLabel { background: transparent; color: #e9b4b4; }
QFrame#errorBanner QLabel[role="title"] { color: #ffd1d1; font-weight: 600; }
QFrame#dropZone { border: 2px dashed #3a3a3a; border-radius: 16px; background: transparent; }
QFrame#dropZone[dragging="true"] { border-color: #2f6be0; background: #132037; }
QFrame#recentList { background: #181818; border: 1px solid #2c2c2c; border-radius: 10px; }

QStatusBar { background: #181818; color: #a3a3a3; border-top: 1px solid #2c2c2c; min-height: 27px; font-size: 12px; }
QStatusBar::item { border: 0; }
QStatusBar QLabel { color: #a3a3a3; font-size: 12px; padding: 0 10px; border-left: 1px solid #2c2c2c; }
/* geçici mesajla (QStatusBar onu x = 6 px'e çizer) aynı hizada: mesaj gelip gidince yazı kaymasın */
QStatusBar QLabel[role="statusHint"] { border: 0; padding-left: 1px; }
)");
}

void apply(QApplication& app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QPalette pal;
    const auto set = [&pal](QPalette::ColorRole role, QRgb rgb) { pal.setColor(role, QColor::fromRgba(rgb)); };
    set(QPalette::Window, kPanel);
    set(QPalette::WindowText, kText);
    set(QPalette::Base, kField);
    set(QPalette::AlternateBase, kCard);
    set(QPalette::ToolTipBase, kCard);
    set(QPalette::ToolTipText, kText);
    set(QPalette::PlaceholderText, kFaint);
    set(QPalette::Text, kText);
    set(QPalette::Button, 0xff202020);
    set(QPalette::ButtonText, kText);
    set(QPalette::BrightText, kWhite);
    set(QPalette::Light, 0xff3a3a3a);
    set(QPalette::Midlight, 0xff2f2f2f);
    set(QPalette::Mid, kLine);
    set(QPalette::Dark, 0xff0c0c0c);
    set(QPalette::Shadow, 0xff000000);
    set(QPalette::Highlight, kAccent);
    set(QPalette::HighlightedText, kWhite);
    set(QPalette::Link, kFocus);
    set(QPalette::LinkVisited, 0xffb8a3ff);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        pal.setColor(QPalette::Disabled, role, QColor::fromRgba(kDisabled));
    pal.setColor(QPalette::Disabled, QPalette::Highlight, QColor(0x3a, 0x3a, 0x3a));
    app.setPalette(pal);
    app.setFont(uiFont());
    app.setStyleSheet(styleSheet());
}

void repolish(QWidget* widget) {
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace theme
