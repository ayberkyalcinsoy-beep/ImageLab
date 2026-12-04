#include "EmptyState.hpp"

#include "Theme.hpp"

#include <QAbstractButton>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <array>
#include <utility>

namespace {

// 56 px'lik yuvarlak rozet, içinde görüntü simgesi (sürüklerken beyaz).
class Badge final : public QWidget {
public:
    explicit Badge(QWidget* parent = nullptr) : QWidget(parent) { setFixedSize(56, 56); }

    void setActive(bool on) {
        active_ = on;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor::fromRgba(theme::kBorder), 1.0));
        p.setBrush(QColor::fromRgba(theme::kCard));
        p.drawEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        theme::drawIcon(p, theme::Icon::Image, QRectF(15, 15, 26, 26),
                        QColor::fromRgba(active_ ? theme::kWhite : theme::kMuted));
    }

private:
    bool active_ = false;
};

// Son açılan dosya satırı: üstte ad ve boyut, altta klasör ve ne zaman açıldığı.
class RecentButton final : public QAbstractButton {
public:
    RecentButton(QString name, QString size, QString dir, QString when, QWidget* parent = nullptr)
        : QAbstractButton(parent), name_(std::move(name)), size_(std::move(size)), dir_(std::move(dir)),
          when_(std::move(when)) {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAccessibleName(name_);
    }

    [[nodiscard]] QSize sizeHint() const override { return {420, 52}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r(rect());
        if (isDown() || underMouse()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor::fromRgba(isDown() ? theme::kPressed : theme::kHover));
            p.drawRoundedRect(r, 7, 7);
        }
        if (hasFocus()) {
            p.setPen(QPen(QColor::fromRgba(theme::kFocus), 1.0));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
        }
        const QRectF box = r.adjusted(10, 8, -10, -8);
        const double line1 = 19.0;
        const double line2 = 17.0;

        QFont base = font();
        p.setFont(base);
        const double sizeWidth = p.fontMetrics().horizontalAdvance(size_);
        p.setPen(QColor::fromRgba(theme::kMuted));
        p.drawText(QRectF(box.right() - sizeWidth, box.top(), sizeWidth, line1), Qt::AlignRight | Qt::AlignVCenter, size_);

        QFont name = base;
        name.setWeight(QFont::Medium);
        p.setFont(name);
        p.setPen(QColor::fromRgba(theme::kText));
        const double nameWidth = box.width() - sizeWidth - 16;
        p.drawText(QRectF(box.left(), box.top(), nameWidth, line1), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(name_, Qt::ElideRight, static_cast<int>(nameWidth)));

        QFont small = base;
        small.setPixelSize(12);
        p.setFont(small);
        const double whenWidth = p.fontMetrics().horizontalAdvance(when_);
        p.setPen(QColor::fromRgba(theme::kFaint));
        p.drawText(QRectF(box.right() - whenWidth, box.top() + line1, whenWidth, line2), Qt::AlignRight | Qt::AlignVCenter,
                   when_);

        p.setFont(theme::monoFont());
        const double dirWidth = box.width() - whenWidth - 16;
        p.drawText(QRectF(box.left(), box.top() + line1, dirWidth, line2), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(dir_, Qt::ElideMiddle, static_cast<int>(dirWidth)));
    }

private:
    QString name_;
    QString size_;
    QString dir_;
    QString when_;
};

QLabel* makeLabel(const QString& text, const char* role) {
    auto* label = new QLabel(text);
    if (role != nullptr) label->setProperty("role", role);
    return label;
}

// "bugün 09:12", "dün", "2 Aralık", "14 Mart 2025"
QString whenText(const QDateTime& when) {
    if (!when.isValid()) return {};
    const QLocale turkish(QLocale::Turkish, QLocale::Turkey);
    const QDate today = QDate::currentDate();
    const QDate day = when.date();
    if (day == today) return QObject::tr("bugün %1").arg(when.toString(QStringLiteral("HH:mm")));
    if (day == today.addDays(-1)) return QObject::tr("dün");
    return turkish.toString(day, day.year() == today.year() ? QStringLiteral("d MMMM") : QStringLiteral("d MMMM yyyy"));
}

QString sizeText(const QString& path) {
    const QSize size = QImageReader(path).size(); // yalnızca dosya başlığı okunur
    return size.isValid() ? QStringLiteral("%1 × %2").arg(size.width()).arg(size.height()) : QString();
}

} // namespace

EmptyState::EmptyState(QWidget* parent) : QWidget(parent) {
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor::fromRgba(theme::kCanvas));
    setPalette(pal);

    // Bırakma alanı
    zone_ = new QFrame;
    zone_->setObjectName(QStringLiteral("dropZone"));
    auto* zone = new QVBoxLayout(zone_);
    zone->setContentsMargins(32, 40, 32, 40);
    zone->setSpacing(14);
    auto* badge = new Badge;
    badge_ = badge;
    title_ = makeLabel(tr("Bir görüntüyü buraya sürükleyip bırakın"), "heading");
    title_->setAlignment(Qt::AlignCenter);
    title_->setWordWrap(true);
    auto* text = makeLabel(tr("PNG, JPEG, BMP ve PPM/PGM dosyaları açılır. Bir tarif dosyası (.txt) bırakırsanız "
                              "adımları açık görüntüye tek tek uygulanır."),
                           "muted");
    text->setAlignment(Qt::AlignCenter);
    text->setWordWrap(true);
    text->setMaximumWidth(420);
    auto* open = new QPushButton(theme::icon(theme::Icon::Open, theme::kWhite, theme::kWhite), tr("Dosya aç"));
    open->setObjectName(QStringLiteral("emptyOpen"));
    open->setProperty("variant", "primary");
    open->setToolTip(tr("Görüntü aç (Ctrl+O)"));
    auto* sample = new QPushButton(tr("Örnek görüntüyle başla"));
    sample->setObjectName(QStringLiteral("emptySample"));
    for (QPushButton* button : {open, sample}) {
        button->setMinimumHeight(36);
        button->setCursor(Qt::PointingHandCursor);
    }
    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addStretch(1);
    buttons->addWidget(open);
    buttons->addWidget(sample);
    buttons->addStretch(1);
    samplesLink_ = new QToolButton;
    samplesLink_->setObjectName(QStringLiteral("emptySamples"));
    samplesLink_->setText(tr("ya da örnek görüntüler klasöründen seçin…"));
    samplesLink_->setToolTip(tr("Farklı biçim ve boyutlarda 20 deneme görüntüsü (samples klasörü)"));
    samplesLink_->setProperty("variant", "link");
    samplesLink_->setCursor(Qt::PointingHandCursor);
    samplesLink_->setVisible(false);
    zone->addWidget(badge, 0, Qt::AlignHCenter);
    zone->addWidget(title_);
    zone->addWidget(text, 0, Qt::AlignHCenter);
    zone->addSpacing(6);
    zone->addLayout(buttons);
    zone->addWidget(samplesLink_, 0, Qt::AlignHCenter);

    // Son açılanlar
    recentSection_ = new QWidget;
    auto* recent = new QVBoxLayout(recentSection_);
    recent->setContentsMargins(0, 0, 0, 0);
    recent->setSpacing(8);
    auto* head = new QHBoxLayout;
    head->setContentsMargins(4, 0, 0, 0);
    head->addWidget(makeLabel(tr("Son açılanlar"), "cardTitle"));
    head->addStretch(1);
    auto* clear = new QToolButton;
    clear->setObjectName(QStringLiteral("clearRecent"));
    clear->setText(tr("Listeyi temizle"));
    clear->setProperty("variant", "link");
    head->addWidget(clear);
    auto* list = new QFrame;
    list->setObjectName(QStringLiteral("recentList"));
    recentRows_ = new QVBoxLayout(list);
    recentRows_->setContentsMargins(4, 4, 4, 4);
    recentRows_->setSpacing(2);
    recent->addLayout(head);
    recent->addWidget(list);

    // Kısayollar
    auto* keys = new QWidget;
    auto* grid = new QGridLayout(keys);
    grid->setContentsMargins(4, 0, 4, 0);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(10);
    const std::array<std::pair<QString, QString>, 6> shortcuts{{
        {QStringLiteral("Ctrl O"), tr("Aç")},
        {QStringLiteral("Ctrl Z"), tr("Geri al")},
        {QStringLiteral("Ctrl Y"), tr("İleri al")},
        {QStringLiteral("F5"), tr("Önizle")},
        {QStringLiteral("Ctrl ↵"), tr("Uygula")},
        {QStringLiteral("Ctrl 0"), tr("Pencereye sığdır")},
    }};
    for (std::size_t i = 0; i < shortcuts.size(); ++i) {
        auto* cell = new QHBoxLayout;
        cell->setSpacing(8);
        auto* key = makeLabel(shortcuts[i].first, "kbd");
        key->setAlignment(Qt::AlignCenter);
        cell->addWidget(key);
        cell->addWidget(makeLabel(shortcuts[i].second, "muted"), 1);
        grid->addLayout(cell, static_cast<int>(i / 3), static_cast<int>(i % 3));
    }

    // Ortalanmış en çok 560 px'lik sütun
    auto* column = new QWidget;
    column->setMaximumWidth(560);
    auto* v = new QVBoxLayout(column);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(28);
    v->addWidget(zone_);
    v->addWidget(recentSection_);
    v->addWidget(keys);

    auto* center = new QHBoxLayout;
    center->addStretch(1);
    center->addWidget(column, 12);
    center->addStretch(1);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 32, 24, 32);
    outer->addStretch(1);
    outer->addLayout(center);
    outer->addStretch(1);

    connect(open, &QPushButton::clicked, this, &EmptyState::openRequested);
    connect(sample, &QPushButton::clicked, this, &EmptyState::sampleRequested);
    connect(samplesLink_, &QToolButton::clicked, this, &EmptyState::samplesFolderRequested);
    connect(clear, &QToolButton::clicked, this, &EmptyState::clearRecentRequested);
    setRecent({});
}

void EmptyState::setSamplesAvailable(bool on) {
    samplesLink_->setVisible(on);
}

void EmptyState::setRecent(const QList<RecentFile>& files) {
    while (QLayoutItem* item = recentRows_->takeAt(0)) {
        if (QWidget* row = item->widget()) {
            // Tıklanan satır bu çağrının içinden silinebilir: hemen değil, olay döngüsünde sil.
            row->setObjectName(QString());
            row->hide();
            row->deleteLater();
        }
        delete item;
    }
    recentPaths_.clear();
    for (const RecentFile& file : files) {
        const QFileInfo info(file.path);
        if (!info.isFile()) continue;
        const QString path = info.absoluteFilePath();
        auto* row = new RecentButton(info.fileName(), sizeText(path), QDir::toNativeSeparators(info.absolutePath()),
                                     whenText(file.opened));
        row->setObjectName(QStringLiteral("recentFile"));
        row->setToolTip(QDir::toNativeSeparators(path));
        connect(row, &QAbstractButton::clicked, this, [this, path] { emit recentRequested(path); });
        recentRows_->addWidget(row);
        recentPaths_ << path;
        if (recentPaths_.size() == kMaxShown) break;
    }
    recentSection_->setVisible(!recentPaths_.isEmpty());
}

void EmptyState::setDragging(bool on) {
    if (dragging_ == on) return;
    dragging_ = on;
    zone_->setProperty("dragging", on);
    theme::repolish(zone_);
    static_cast<Badge*>(badge_)->setActive(on);
    title_->setText(on ? tr("Bırakın, görüntü açılsın") : tr("Bir görüntüyü buraya sürükleyip bırakın"));
}
