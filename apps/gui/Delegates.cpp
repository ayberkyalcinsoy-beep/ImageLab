#include "Delegates.hpp"

#include "Theme.hpp"

#include <QPainter>
#include <QTreeView>

namespace {

void fillRounded(QPainter* painter, const QRectF& rect, const QColor& color, double radius) {
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRoundedRect(rect, radius, radius);
}

void drawElided(QPainter* painter, const QRectF& box, const QString& text, Qt::TextElideMode mode,
                Qt::Alignment align = Qt::AlignLeft) {
    if (box.width() <= 0.0) return;
    const QString shown = painter->fontMetrics().elidedText(text, mode, static_cast<int>(box.width()));
    painter->drawText(box, static_cast<int>(align | Qt::AlignVCenter), shown);
}

} // namespace

// ---------------------------------------------------------------- filtre ağacı

void FilterItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->fillRect(opt.rect, QColor::fromRgba(theme::kPanel)); // stilin kendi seçim zemini görünmesin
    const QRectF row = QRectF(opt.rect).adjusted(0, 0, 0, -1);  // satırlar arası 1 px
    const bool hover = (opt.state & QStyle::State_MouseOver) != 0;
    const bool selected = (opt.state & QStyle::State_Selected) != 0;

    if (!index.parent().isValid()) {
        // Kategori: tıklayınca açılır / kapanır (seçilemez).
        if (hover) fillRounded(painter, row, QColor::fromRgba(theme::kHover), 6);
        if ((opt.state & QStyle::State_HasFocus) != 0) { // klavyeyle gelindi
            painter->setPen(QPen(QColor::fromRgba(theme::kFocus), 1.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(row.adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
        }
        const auto* tree = qobject_cast<const QTreeView*>(opt.widget);
        const bool open = tree != nullptr && tree->isExpanded(index);
        theme::drawIcon(*painter, open ? theme::Icon::ChevronDown : theme::Icon::ChevronRight,
                        QRectF(row.left() + 8, row.center().y() - 7, 14, 14), QColor::fromRgba(theme::kFaint));

        const QString count = index.data(kCountRole).toString();
        painter->setFont(opt.font);
        const double countWidth = painter->fontMetrics().horizontalAdvance(count);
        const QRectF countBox(row.right() - 8 - countWidth, row.top(), countWidth, row.height());
        painter->setPen(QColor::fromRgba(theme::kFaint));
        painter->drawText(countBox, Qt::AlignVCenter | Qt::AlignRight, count);

        QFont bold = opt.font;
        bold.setWeight(QFont::DemiBold);
        painter->setFont(bold);
        painter->setPen(QColor::fromRgba(theme::kText));
        const double left = row.left() + 28;
        drawElided(painter, QRectF(left, row.top(), countBox.left() - 8 - left, row.height()), opt.text, Qt::ElideRight);
    } else {
        QFont font = opt.font;
        QColor ink = QColor::fromRgba(theme::kTextSoft);
        if (selected) {
            fillRounded(painter, row, theme::mix(theme::kPanel, theme::kAccent, 0.30), 6);
            ink = QColor::fromRgba(theme::kWhite);
            font.setWeight(QFont::Medium);
        } else if (hover) {
            fillRounded(painter, row, QColor::fromRgba(theme::kHover), 6);
        }
        painter->setFont(font);
        painter->setPen(ink);
        drawElided(painter, row.adjusted(30, 0, -10, 0), opt.text, Qt::ElideRight);
    }
    painter->restore();
}

QSize FilterItemDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
    return {120, kRowHeight};
}

// ---------------------------------------------------------------- geçmiş

void HistoryItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index); // öğenin yazı tipi (geri alınmışsa eğik) burada gelir
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->fillRect(opt.rect, QColor::fromRgba(theme::kCard));
    const QRectF row = QRectF(opt.rect).adjusted(0, 1, 0, -1); // satırlar arası 2 px
    const bool current = (opt.state & QStyle::State_Selected) != 0;
    const bool hover = (opt.state & QStyle::State_MouseOver) != 0;
    const bool undone = index.data(kUndoneRole).toBool();

    if (current)
        fillRounded(painter, row, theme::mix(theme::kCard, theme::kAccent, 0.24), 7);
    else if (hover)
        fillRounded(painter, row, QColor::fromRgba(theme::kHover), 7);

    // Sıra rozeti: 0 = orijinal. Geri alınan adımın rozeti kesik çizgili.
    const QRectF badge(row.left() + 8, row.center().y() - 10, 20, 20);
    QColor badgeInk(0xc8, 0xc8, 0xc8);
    if (current) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor::fromRgba(theme::kAccent));
        painter->drawEllipse(badge);
        badgeInk = QColor::fromRgba(theme::kWhite);
    } else if (undone) {
        painter->setPen(QPen(QColor(0x5a, 0x5a, 0x5a), 1.0, Qt::DashLine));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(badge.adjusted(0.5, 0.5, -0.5, -0.5));
        badgeInk = QColor::fromRgba(theme::kFaint);
    } else {
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(0x2a, 0x2a, 0x2a));
        painter->drawEllipse(badge);
    }
    QFont small = opt.font;
    small.setItalic(false);
    small.setPixelSize(12);
    painter->setFont(small);
    painter->setPen(badgeInk);
    painter->drawText(badge, Qt::AlignCenter, QString::number(index.row()));

    // Ad ve tarif satırı
    const double x = badge.right() + 10;
    const double width = row.right() - 8 - x;
    const double top = row.center().y() - 18;
    QFont title = opt.font;
    if (current) title.setWeight(QFont::Medium);
    painter->setFont(title);
    painter->setPen(undone    ? QColor::fromRgba(theme::kFaint)
                    : current ? QColor::fromRgba(theme::kWhite)
                              : QColor::fromRgba(theme::kText));
    drawElided(painter, QRectF(x, top, width, 19), opt.text, Qt::ElideRight);

    QFont mono = theme::monoFont();
    mono.setItalic(undone);
    painter->setFont(mono);
    painter->setPen(undone ? QColor(0x7a, 0x7a, 0x7a) : current ? QColor(0xc8, 0xc8, 0xc8) : QColor::fromRgba(theme::kMuted));
    drawElided(painter, QRectF(x, top + 19, width, 17), index.data(kDetailRole).toString(), Qt::ElideRight);
    painter->restore();
}

QSize HistoryItemDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
    return {200, kRowHeight};
}
