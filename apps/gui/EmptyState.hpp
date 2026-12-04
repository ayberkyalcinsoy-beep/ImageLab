#pragma once
// Görüntü açık değilken tuvalde görünen karşılama ekranı (tasarım: "Boş durum" panosu):
// bırakma alanı, son açılan dosyalar ve kısayollar. Pencereye dosya sürüklenince alan vurgulanır.

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

class QFrame;
class QLabel;
class QToolButton;
class QVBoxLayout;

class EmptyState : public QWidget {
    Q_OBJECT

public:
    struct RecentFile {
        QString path;
        QDateTime opened;
    };
    static constexpr int kMaxShown = 5;

    explicit EmptyState(QWidget* parent = nullptr);

    // Son açılanlar; artık var olmayan dosyalar gösterilmez. Liste boşsa bölüm gizlenir.
    void setRecent(const QList<RecentFile>& files);
    [[nodiscard]] QStringList recentPaths() const { return recentPaths_; }

    void setDragging(bool on);
    [[nodiscard]] bool isDragging() const noexcept { return dragging_; }

    // Örnek görüntüler klasörü bulunduysa "klasörden seçin" bağlantısı görünür.
    void setSamplesAvailable(bool on);

signals:
    void openRequested();
    void sampleRequested();
    void samplesFolderRequested();
    void recentRequested(const QString& path);
    void clearRecentRequested();

private:
    QFrame* zone_ = nullptr;
    QWidget* badge_ = nullptr;
    QLabel* title_ = nullptr;
    QToolButton* samplesLink_ = nullptr;
    QWidget* recentSection_ = nullptr;
    QVBoxLayout* recentRows_ = nullptr;
    QStringList recentPaths_;
    bool dragging_ = false;
};
