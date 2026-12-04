#pragma once
// Liste satırlarının çizimi (tasarımdaki satır biçimleri).
//   FilterItemDelegate   filtre ağacı: kategori satırı (ok, kalın ad, sağda sayı) ve girintili filtre satırı
//   HistoryItemDelegate  geçmiş: sıra rozeti, adım adı, altında tarif satırı (eş aralıklı yazı)
// Satırın durumu (seçili, üzerinde, geri alınmış) yalnızca renk ve rozetle değil, yazı biçimiyle de
// ayrılır: geri alınan adımlar eğik yazılır.

#include <QStyledItemDelegate>

class FilterItemDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    static constexpr int kCountRole = Qt::UserRole + 1; // kategori satırında gösterilen filtre sayısı
    static constexpr int kRowHeight = 31;               // 30 px satır + 1 px aralık

    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

class HistoryItemDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    static constexpr int kDetailRole = Qt::UserRole + 1; // alt satır: "invert", "örnek.png"
    static constexpr int kUndoneRole = Qt::UserRole + 2; // geri alınmış (ileri alınabilir) adım
    static constexpr int kRowHeight = 46;

    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};
