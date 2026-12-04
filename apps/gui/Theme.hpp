#pragma once
// Koyu, tonsuz gri tema (Faz 5 tasarımı: "Renkler, yazı ve bileşenler" panosu).
// Zeminler renksiz gridir: görüntünün renkleri çevreden etkilenmeden değerlendirilir. Tek vurgu rengi
// seçimi ve birincil eylemi gösterir. Renkler, yazı tipi, simgeler ve Qt stil sayfası (QSS) burada.

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QPixmap>
#include <QString>

class QApplication;
class QPainter;
class QRectF;
class QWidget;

namespace theme {

// Renkler (0xAARRGGBB). Metin renklerinin panel zeminine karşıtlığı: metin 15:1, ikincil 7:1, soluk 5,5:1.
inline constexpr QRgb kCanvas = 0xff101010;   // görüntünün arkası
inline constexpr QRgb kPanel = 0xff181818;    // kenar çubukları, başlık, durum çubuğu
inline constexpr QRgb kCard = 0xff1f1f1f;     // denetçi kartları, menüler
inline constexpr QRgb kField = 0xff151515;    // giriş kutuları, segment zemini
inline constexpr QRgb kHover = 0xff262626;    // fareyle üzerine gelince
inline constexpr QRgb kPressed = 0xff303030;  // basılı, segmentte seçili
inline constexpr QRgb kLine = 0xff2c2c2c;     // ayraç, kart kenarı
inline constexpr QRgb kBorder = 0xff353535;   // düğme ve giriş kenarı
inline constexpr QRgb kTrack = 0xff343434;    // kaydırıcı yolu
inline constexpr QRgb kText = 0xffececec;     // ana yazı
inline constexpr QRgb kTextSoft = 0xffd4d4d4; // liste satırları
inline constexpr QRgb kMuted = 0xffa3a3a3;    // açıklama, değer, eksen
inline constexpr QRgb kFaint = 0xff8f8f8f;    // en açık okunur yazı
inline constexpr QRgb kDisabled = 0xff6b6b6b; // devre dışı
inline constexpr QRgb kAccent = 0xff2f6be0;   // seçim, birincil düğme, dolgu (beyaz yazıyla 4,9:1)
inline constexpr QRgb kFocus = 0xff7aa7ff;    // klavye odağı
inline constexpr QRgb kInputLine = 0xffff9b52; // histogramda girdi çizgisi
inline constexpr QRgb kError = 0xffff8a8a;    // hata simgesi
inline constexpr QRgb kWhite = 0xffffffff;

// a ile b arasında doğrusal karışım: t = 0 → a, t = 1 → b (ör. vurgunun %30'u panelin üstünde).
[[nodiscard]] QColor mix(QRgb a, QRgb b, double t);

enum class Icon {
    Open, Save, Undo, Redo, Search, Split, Side, Single, ZoomIn, ZoomOut, Fit, Check,
    RecipeLoad, RecipeSave, ChevronRight, ChevronDown, Image, ArrowsLeftRight, Warning,
};

// Çizgi simgesi; her boyutta ve ekran ölçeğinde keskin. Devre dışı soluk; üzerine gelince ve seçiliyken
// (QIcon::On) `active` rengi.
[[nodiscard]] QIcon icon(Icon which, QRgb normal = kText, QRgb active = kWhite);
// 24 × 24'lük çizimi box'a sığdırarak çiz (özel boyanan bileşenler için).
void drawIcon(QPainter& painter, Icon which, const QRectF& box, const QColor& color);
// Uygulama işareti: vurgu renginde kare, içinde yarısı dolu daire (önce / sonra).
[[nodiscard]] QPixmap logo(int size, qreal devicePixelRatio);
// Pencere ve görev çubuğu simgesi: logo 16–256 px boyutlarında (exe'deki ImageLab.ico da bundan üretilir).
[[nodiscard]] QIcon appIcon();

[[nodiscard]] QFont uiFont();   // Segoe UI Variable (yoksa Segoe UI), 13 px
[[nodiscard]] QFont monoFont(); // Cascadia Mono (yoksa Consolas), 12 px: tarif satırları

[[nodiscard]] QString styleSheet();
// Fusion biçemi + koyu palet + yazı tipi + stil sayfası.
void apply(QApplication& app);
// Dinamik bir özellik (ör. "dragging") değişince stil sayfası kurallarını yeniden uygula.
void repolish(QWidget* widget);

} // namespace theme
