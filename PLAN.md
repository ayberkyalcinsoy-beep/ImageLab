# ImageLab — Proje Planı

C++ ile sıfırdan yazılmış görüntü işleme kütüphanesi **imglib** + onu kullanan küçük masaüstü uygulaması **ImageLab**.
Akış: kullanıcı resmi açar → filtre ve parametre seçer → kütüphane işler → sonuç ekranda, istenirse kaydedilir.

> **Altın kural:** Görüntü işleme kodunun tamamı bizim. Qt yalnızca pencere, buton ve resmi ekranda göstermek için.
> OpenCV yok; `QImage::scaled()`, `QImage::convertToFormat(Grayscale8)` gibi Qt'nin hazır işleme fonksiyonları da yok — yoksa kütüphanenin anlamı kalmaz.

---

## 0. Final ürün ne yapar? (girdi → çıktı)

**Girdi:** bir resim dosyası (JPG / PNG / BMP) + seçilen işlem + parametre (ör. bulanıklık şiddeti σ).
**Çıktı:** işlenmiş yeni resim — ekranda orijinalin yanında gösterilir, istenirse dosyaya kaydedilir. Bazı işlemler ek bilgi de verir: nesne sayısı, eşik değeri, histogram, işlem süresi.

| Girdi | İşlem | Çıktı | Gerçek hayatta |
|---|---|---|---|
| Renkli fotoğraf | Gri ton, sepya, negatif | Siyah-beyaz / eski fotoğraf / negatif görünüm | Fotoğraf filtreleri |
| Fotoğraf | Gauss bulanıklaştırma | Yumuşatılmış fotoğraf | Yüz / plaka gizleme, arka plan bulanıklığı |
| Fotoğraf | Keskinleştirme | Detayları belirginleşmiş fotoğraf | Hafif bulanık çekimi kurtarma |
| Fotoğraf | Sobel / Canny | Siyah zeminde beyaz kenar çizgileri | Şerit takibi, nesne tanımanın ilk adımı |
| Karanlık / soluk fotoğraf | Histogram eşitleme | Detayları görünür hale gelmiş fotoğraf | Röntgen, gece kamerası iyileştirme |
| Gölgeli belge fotoğrafı | Otsu eşik | Temiz siyah-beyaz "taranmış" sayfa | Telefon belge tarayıcıları |
| Karıncalı (gürültülü) fotoğraf | Median | Temizlenmiş fotoğraf | Eski fotoğraf onarma |
| Masadaki paralar / hücreler | Eşik + bağlı bileşen | Her nesne ayrı renkte + **"11 nesne bulundu"** | Ürün / hücre sayma |
| Büyük fotoğraf | Boyutlandır, kırp, döndür | Yeni boyutlu resim | Küçük resim (thumbnail) üretme |

**Demoda öne çıkacak hazır zincirler** (tek tık, `Pipeline` ile — projeye "gerçekten işe yarıyor" hissi verir):
- **Belge tarama:** gri → hafif Gauss → Otsu eşik → temiz siyah-beyaz sayfa
- **Nesne sayma:** gri → Otsu eşik → bağlı bileşen etiketleme → renkli etiketler + "N nesne bulundu"

Bu yüzden Faz 6'da ilk yapılacaklar Otsu ve bağlı bileşen etiketleme. ✅ İkisi de Faz 6'da tek tıklık hazır zincir oldu (`document_scan`, `count_objects`); `samples/` klasöründeki `belge.jpg` ve `paralar.jpg` ile denenir.

## 1. Kapsam

| Parça | Ne | Neden |
|---|---|---|
| `imglib` | Statik kütüphane: görüntü sınıfı, dosya okuma/yazma, algoritmalar, filtre API'si | Projenin kalbi; GUI'den tamamen bağımsız |
| `ImageLab` | Qt 6 masaüstü uygulaması | İstenen final ürün |
| `imglib-cli` | Komut satırı aracı | Kütüphanenin GUI'siz çalıştığını kanıtlar; GUI hazır olmadan algoritmaları denemeyi sağlar |
| `tests` | Birim testleri (GoogleTest) | Doğruluk + mühendislik puanı |

## 2. Teknoloji kararları

| Konu | Seçim | Gerekçe |
|---|---|---|
| Dil | **C++20** | `std::jthread`, `std::numbers::pi`, concepts |
| Derleme sistemi | **CMake** | IDE bağımsız: VS Code, Visual Studio, Qt Creator hepsi açar |
| Derleyici | **GCC** (MSYS2 UCRT64) | Tek kurulumla derleyici + CMake + Ninja + Qt 6 gelir; Qt hesabı ve VS Installer gerekmez |
| GUI | **Qt 6 Widgets** (MSYS2 paketi `qt6-base`) | Menü, dosya diyaloğu, slider, yerleşim hazır; yaygın standart |
| IDE | **VS Code** + *C/C++* ve *CMake Tools* eklentileri | Zaten kurulu; derle / çalıştır / hata ayıkla tek tık |
| PNG/JPG | **stb_image / stb_image_write** | Tek başlık dosyası, kamu malı. Codec yazmak dersin konusu değil |
| BMP / PPM / PGM | **Kendimiz yazarız** | Binary I/O ve başlık ayrıştırma — C++ becerisi gösterir |
| Test | **GoogleTest** | CMake `FetchContent` ile kendisi iner, kurulum yok |

> **GUI alternatifi:** Qt istemezsen Dear ImGui + GLFW (CMake ile otomatik iner). Daha "geliştirici aracı" gibi görünür, dosya diyaloğu için ek kütüphane gerekir. Bu plan Qt üzerine kurulu; mimari ikisinde de aynı.

### Ortam ve kısıtlar (4 Aralık 2026)

- **Hoca kısıtı:** yok ("C++ ile ilgili proje yapın") → dış kütüphane, C++ sürümü ve IDE serbest.
- **Var:** VS Code (eklentisiz), Git, winget, ~60 GB boş disk. Visual Studio Community 2026 da var ama C++ iş yükü kurulu değil; kullanılmayacak.
- **Yok:** C++ derleyici, CMake, Qt.
- **Faz 0'da kuruldu:** MSYS2 UCRT64 → GCC 16.2.0, CMake 4.5.1, Ninja 1.13.2, Qt 6 (`qt6-base`); VS Code eklentileri; `C:\msys64\ucrt64\bin` kullanıcı PATH'inde.
- **Not:** VS Code yalnızca editör, derleyici içermez. Derleyici ve kütüphaneler MSYS2'den gelir.

**Kurulum** (yaklaşık 0,5–1 GB indirme, 2–3 GB disk):
1. `winget install --id MSYS2.MSYS2 -e` → `C:\msys64`
2. MSYS2 UCRT64 içinde: `pacman -S --needed mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-qt6-base`
3. VS Code eklentileri: `ms-vscode.cpptools`, `ms-vscode.cmake-tools`
4. `C:\msys64\ucrt64\bin` → kullanıcı PATH'i (exe'nin Qt DLL'lerini bulması için)

## 3. Mimari

```text
   ImageLab (Qt 6 GUI)            imglib-cli
   pencere, slider, gösterim      argv -> Pipeline
             │                          │
             └────────────┬─────────────┘
                          ▼  yalnızca imglib API'si
 ┌────────────────────────────────────────────────────────┐
 │ imglib  (statik kütüphane, Qt/GUI bağımlılığı YOK)     │
 │                                                        │
 │  core : BasicImage<T>, Kernel, BorderMode              │
 │  io   : load/save -> PPM, BMP (bizim), PNG, JPG (stb)  │
 │  ops  : nokta, geometri, filtre, kenar, morfoloji      │
 │  api  : Filter, FilterRegistry, Pipeline               │
 └────────────────────────────────────────────────────────┘
                          ▲
                 tests (GoogleTest)
```

**Bağımlılık kuralları**
1. `imglib` hiçbir Qt/GUI başlığı içermez (`QImage`, `QString` yasak).
2. GUI işleme yapmaz; yalnızca `imglib` çağırır, sonucu gösterir.
3. Yeni filtre = 1 sınıf + 1 kayıt satırı. GUI kodu değişmez (açık/kapalı prensibi).

## 4. Klasör yapısı

```text
ImageLab/
├─ CMakeLists.txt
├─ CMakePresets.json              debug / release (MSYS2 UCRT64 + Ninja)
├─ README.md
├─ PLAN.md
├─ lib/                           → imglib (statik kütüphane)
│  ├─ CMakeLists.txt
│  ├─ include/imglib/             → dışa açık başlıklar
│  │  ├─ Image.hpp                BasicImage<T>, Image, ImageF, BorderMode
│  │  ├─ Kernel.hpp
│  │  ├─ io.hpp                   load / save
│  │  ├─ ops/point.hpp            gri, negatif, parlaklık, gamma, eşik
│  │  ├─ ops/geometry.hpp         çevir, döndür, kırp, yeniden boyutlandır
│  │  ├─ ops/filter.hpp           konvolüsyon, Gauss, median, keskinleştirme
│  │  ├─ ops/edge.hpp             Sobel, Laplacian, Canny
│  │  ├─ ops/morph.hpp            erozyon, genişleme
│  │  ├─ ops/histogram.hpp        histogram, eşitleme, Otsu
│  │  ├─ Filter.hpp               Filter, ParamSpec, Params
│  │  ├─ FilterRegistry.hpp
│  │  └─ Pipeline.hpp
│  └─ src/                        → .cpp dosyaları (aynı düzen) + builtin_filters.cpp
├─ third_party/stb/               stb_image.h, stb_image_write.h
├─ apps/
│  ├─ cli/main.cpp                → imglib-cli.exe
│  └─ gui/                        → ImageLab.exe
│     ├─ main.cpp
│     ├─ MainWindow.hpp/.cpp
│     ├─ ParamPanel.hpp/.cpp      ParamSpec → slider + spinbox
│     ├─ ImageView.hpp/.cpp       zoom/kaydırmalı gösterim
│     ├─ HistogramWidget.hpp/.cpp
│     └─ QtBridge.hpp/.cpp        imglib::Image → QImage (tek temas noktası)
├─ tests/                         → GoogleTest
└─ samples/                       → deneme görselleri
```

**Kök `CMakeLists.txt` taslağı**

```cmake
cmake_minimum_required(VERSION 3.25)
project(ImageLab LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/utf-8 /W4)   # biri VS ile derlerse: Türkçe karakterler için şart (bkz. §12)
else()
    add_compile_options(-Wall -Wextra)
endif()

add_subdirectory(lib)        # imglib (statik)
add_subdirectory(apps/cli)   # imglib-cli
add_subdirectory(apps/gui)   # ImageLab: find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)

enable_testing()
add_subdirectory(tests)      # GoogleTest, FetchContent ile
```

## 5. Çekirdek tasarım

### 5.1 Görüntü sınıfı

```cpp
namespace imglib {

template <class T>
class BasicImage {
public:
    BasicImage() = default;
    BasicImage(int width, int height, int channels, T fill = T{}); // geçersiz boyut → std::invalid_argument

    int  width() const noexcept;
    int  height() const noexcept;
    int  channels() const noexcept;             // 1 = gri, 3 = RGB, 4 = RGBA
    bool empty() const noexcept;

    T&       at(int x, int y, int c = 0);       // Debug'da sınır kontrolü
    const T& at(int x, int y, int c = 0) const;
    T*       row(int y) noexcept;               // sıcak döngüler için hızlı erişim
    const T* row(int y) const noexcept;

private:
    int w_ = 0, h_ = 0, ch_ = 0;
    std::vector<T> px_;                         // RGBRGB… satır satır
};

using Image  = BasicImage<std::uint8_t>;        // dış API
using ImageF = BasicImage<float>;               // ara hesap

enum class BorderMode { Clamp, Reflect, Zero }; // resim dışına taşan komşu piksel nasıl okunur

} // namespace imglib
```

- Pikseller tek `std::vector` içinde, satır satır, kanallar yan yana.
- Kopyalama/taşıma `std::vector`'den bedava gelir (Rule of Zero); fonksiyondan resim döndürmek ucuz (move).
- `ImageF` ara hesaplar için: konvolüsyon ve gradyanı `float`'ta yap, en sonda `uint8`'e kırp.

### 5.2 Dosya okuma / yazma

```cpp
namespace imglib {

struct IOError : std::runtime_error { using std::runtime_error::runtime_error; };

Image load(const std::filesystem::path& file);                   // formatı uzantıdan seçer
void  save(const Image& img, const std::filesystem::path& file);  // hata → IOError

} // namespace imglib
```

- `.ppm/.pgm` (P5/P6) ve `.bmp` (24-bit, sıkıştırmasız): **elle**.
- `.png/.jpg`: stb. Dosyayı `std::ifstream` ile belleğe oku → `stbi_load_from_memory` (Türkçe karakterli yollar için şart, bkz. §12).
- MVP: 1 (gri) ve 3 (RGB) kanal. RGBA gelirse RGB'ye çevir; alfa desteği sonra.

### 5.3 Algoritmalar = saf fonksiyonlar

```cpp
namespace imglib::ops {

Image grayscale(const Image& src);
Image brightnessContrast(const Image& src, int brightness, double contrast);
Image resize(const Image& src, int newW, int newH, Interp interp = Interp::Bilinear);
Image convolve(const Image& src, const Kernel& k, BorderMode border = BorderMode::Clamp);
Image gaussianBlur(const Image& src, double sigma, BorderMode border = BorderMode::Clamp);
Image sobel(const Image& src);
// ...

} // namespace imglib::ops
```

Girdiyi değiştirmez, yeni resim döndürür → test etmesi ve zincirlemesi kolay.

### 5.4 Filtre API'si — GUI'yi otomatikleştiren kısım

```cpp
namespace imglib {

struct ParamSpec {                  // GUI bu tanımdan slider üretir
    std::string key;                // "sigma"
    std::string label;              // "Sigma (σ)"
    double min, max, def, step;
};
using Params = std::map<std::string, double>;

class Filter {                      // Strategy deseni
public:
    virtual ~Filter() = default;
    virtual std::string id() const = 0;         // "gaussian"              → CLI, tarif dosyası
    virtual std::string name() const = 0;       // "Gauss Bulanıklaştırma" → GUI
    virtual std::string category() const = 0;   // "Bulanıklaştırma"       → GUI ağacı
    virtual std::vector<ParamSpec> params() const { return {}; }
    virtual Image apply(const Image& src, const Params& p) const = 0;
};

class GaussianBlur final : public Filter {
public:
    std::string id() const override       { return "gaussian"; }
    std::string name() const override     { return "Gauss Bulanıklaştırma"; }
    std::string category() const override { return "Bulanıklaştırma"; }
    std::vector<ParamSpec> params() const override {
        return {{"sigma", "Sigma (σ)", 0.1, 10.0, 1.5, 0.1}};
    }
    Image apply(const Image& src, const Params& p) const override {
        return ops::gaussianBlur(src, p.at("sigma"));
    }
};

class FilterRegistry {              // Factory + Registry
public:
    using Factory = std::function<std::unique_ptr<Filter>()>;
    static FilterRegistry& instance();
    void add(Factory make);
    std::vector<const Filter*> list() const;                     // GUI ağacı, CLI --list
    std::unique_ptr<Filter> create(const std::string& id) const; // CLI, tarif dosyası
};

void registerBuiltinFilters();      // main()'de bir kez çağrılır (bkz. §12)

class Pipeline {                    // Composite: filtre zinciri
public:
    void add(std::unique_ptr<Filter> f, Params p);
    Image run(const Image& src) const;
private:
    std::vector<std::pair<std::unique_ptr<Filter>, Params>> steps_;
};

} // namespace imglib
```

**Nasıl işler:** GUI açılışta `FilterRegistry::list()` ile filtreleri kategoriye göre ağaca dizer. Seçilen filtrenin `params()` listesinden her parametre için slider + spinbox üretir. Değer değişince `apply()` çağırır. Yeni filtre eklemek için GUI'ye hiç dokunulmaz.

## 6. Algoritmalar (öncelik sırasıyla)

### MVP — olmazsa olmaz

| Kategori | İşlem | Uygulama notu |
|---|---|---|
| Nokta | Gri tonlama | `0.299·R + 0.587·G + 0.114·B` |
| Nokta | Negatif | `255 − p` |
| Nokta | Parlaklık / kontrast | `clamp(α·p + β)` |
| Nokta | Gamma düzeltme | 256 elemanlık tablo (LUT, `std::array`) → çok hızlı |
| Nokta | Eşikleme | sabit eşik → siyah/beyaz |
| Geometri | Yatay/dikey çevir, 90° döndür, kırp | indeks dönüşümü |
| Geometri | Yeniden boyutlandır | en yakın komşu + bilinear |
| Komşuluk | Genel konvolüsyon | `Kernel` + `BorderMode` (uzat / yansıt / sıfır); kenar kararı önceden hesaplanan indeks tablosunda |
| Komşuluk | Box blur, Gauss blur | Box: **kayan toplam** → yarıçaptan bağımsız O(1)/piksel. Gauss **ayrılabilir**: yatay + dikey 1D geçiş |
| Komşuluk | Keskinleştirme | 3×3 çekirdek ve unsharp mask (eşikli) |
| Komşuluk | Median filtre | **Huang kayan histogramı**: pencere kayınca yalnızca giren/çıkan sütun güncellenir, ortanca adım adım kaydırılır; tuz-biber gürültüsünü siler. Testte referans `std::nth_element` |
| Kenar | Sobel | ayrılabilir `[−1 0 1] × [1 2 1]` → `Gx`, `Gy` → `√(Gx² + Gy²)`, 0–255'e ölçekle |
| Histogram | Hesaplama + eşitleme | birikimli dağılım (CDF) ile yeniden eşleme; renkli resimde parlaklık (Y) üzerinden, renk farkları korunur |

Bu tablonun hepsi Faz 4'te ✅.

### İyi olur

| İşlem | Not |
|---|---|
| ✅ Otsu otomatik eşik | histogramda sınıflar arası varyansı maksimize et; yanında uyarlamalı (yerel ortalama) eşik (Faz 6) |
| ✅ Laplacian, Prewitt | yeni çekirdek, aynı konvolüsyon kodu (Faz 4) |
| ✅ Morfoloji: erozyon, genişleme, açma, kapama | komşulukta min / max; kare ya da disk yapı elemanı (Faz 6) |
| ✅ RGB ↔ HSV | ton kaydırma, doygunluk, parlaklık (Faz 6) |
| ✅ Sepya, emboss, piksel mozaik, vinyet | demo için etkileyici, yazması kolay (sepya Faz 2, emboss Faz 4, mozaik ve vinyet Faz 6) |
| ✅ Gürültü ekleme (tuz-biber, Gauss) | median / Gauss ile temizleme demosu; tohumlu, her seferinde aynı gürültü (Faz 6) |
| ✅ Otomatik kontrast (histogram germe) | min–max normalizasyon; uçlardan yüzdelik kırpma ile aykırı pikseller yok sayılır (Faz 4) |
| ✅ Özel 3×3 çekirdek | ağırlıkları kullanıcı girer; bölen, ofset, mutlak değer, kenar modu (Faz 4) |

### Bonus — yüksek not

| İşlem | Not |
|---|---|
| ✅ **Canny** kenar dedektörü | Gauss → Sobel (büyüklük + yön) → maksimum olmayanı bastır → çift eşik → histerezis (Faz 6) |
| ✅ Floyd–Steinberg dithering | hata yayma; gri ya da renkli, kanal başına 2–16 ton (Faz 6) |
| ✅ Bağlı bileşen etiketleme | iki geçişli union-find, 4 / 8 komşuluk, en küçük alan süzgeci; nesne sayma (Faz 6) |
| ✅ Hough doğru dönüşümü | (ρ, θ) birikim dizisi; Canny kenarlarından, bulunan doğrular kırmızıyla çizilir (Faz 6) |
| ✅ Bilateral filtre | kenarı koruyan yumuşatma: ağırlık = uzaklık Gauss'u × renk farkı Gauss'u (Faz 6) |
| ✅ Keyfi açıyla döndürme | ters eşleme + bilinear; tuval sığacak kadar büyütülebilir (Faz 6) |
| ✅ Çok çekirdekli işleme | satırlar parçalara bölünür, kalıcı iş parçacığı havuzu çalıştırır; `imglib-cli --bench` tek / çok iş parçacığı tablosu (Faz 6, aşağıda) |
| Integral image | O(1) box blur; büyük çekirdekte dramatik hızlanma. ✅ Faz 4'te **kayan toplamla** yapıldı: aynı O(1), tam görüntü boyu tablo yerine satır başına toplam |

### Faz 4 hız ölçümü

2880 × 1920 RGB (5,5 MP), tek iş parçacığı, GCC `-O3` (Release), her filtre ayrı çalıştırılıp 3 denemenin en iyisi:

| Filtre | Süre | Yorum |
|---|---:|---|
| `box_blur radius=2` / `radius=50` | 60 / 61 ms | yarıçaptan bağımsız (kayan toplam) |
| `gaussian sigma=2` / `sigma=20` | 77 / 392 ms | ayrılabilir: 2 × 13 / 2 × 121 dokunuş (tam 2B'de 169 / 14 641) |
| `median radius=1` / `5` / `15` | 164 / 529 / 1425 ms | Huang: piksel başına O(r) |
| `sharpen` · `unsharp` | 66 · 96 ms | |
| `sobel` · `prewitt` · `laplacian` · `emboss` | 71 · 73 · 39 · 33 ms | kenarlar gri tek kanalda hesaplanır |
| `equalize` · `auto_contrast` | 25 · 59 ms | histogram + 256'lık tablo |
| `kernel3x3` (keskinleştirme) | 65 ms | sıfır ağırlıklar atlanır |

İç döngüler düz bellek üzerinde çalışır: satır kenarları genişletilmiş bir kopyaya alınır, her ağırlık için bütün satır
tek seferde çarpılıp toplanır → derleyici SIMD ile vektörleştirir (Gauss σ=20'de 1324 → 392 ms). Çok çekirdek aşağıda.

### Faz 6 hız ölçümü: tek / çok iş parçacığı

`imglib-cli --bench --repeat 5`: 1920 × 1080 RGB yapay görüntü, her filtre varsayılan ayarlarıyla, 5 denemenin en
iyisi. Intel Core i5-13450HX (10 çekirdek, 16 mantıksal), GCC 16 `-O3`. Sonuç bayt bayt aynıdır: her parça yalnızca
kendi satırlarını yazar (`tests/test_parallel.cpp` 1, 2, 3, 7 ve otomatik iş parçacığıyla karşılaştırır).

| Filtre | 1 iş parçacığı | 16 iş parçacığı | Hızlanma | Neden |
|---|---:|---:|---:|---|
| `median` | 249 ms | 22 ms | 11,4× | piksel başına ağır iş, satırlar bağımsız |
| `bilateral` | 1399 ms | 164 ms | 8,5× | |
| `rotate_free` · `pixelate` | 47 · 12 ms | 5,8 · 1,4 ms | 8,0× · 8,4× | |
| `hsv` · `sepia` · `vignette` | 52 · 12 · 21 ms | 8,0 · 2,0 · 3,5 ms | 6,6× · 6,0× · 5,9× | piksel başına kayan nokta hesabı |
| `invert` · `gamma` · `equalize` | 2,6 · 2,7 · 8,7 ms | 0,7 · 0,6 · 1,9 ms | 4,0× · 4,2× · 4,7× | tablo bakışı: bellek hızıyla sınırlı |
| `gaussian` · `sharpen` · `sobel` · `canny` | 24 · 25 · 18 · 30 ms | 6,1 · 8,1 · 6,7 · 10,5 ms | 3,9× · 3,1× · 2,6× · 2,9× | float ara görüntüler, birkaç geçiş |
| `document_scan` · `count_objects` | 18 · 34 ms | 7,0 · 19 ms | 2,6× · 1,8× | zincirin bir kısmı sıralı |
| `components` · `dither` | 21 · 37 ms | 16 · 35 ms | 1,3× · 1,1× | algoritma sıralı (aşağıda) |
| **39 filtrenin toplamı** | **2244 ms** | **394 ms** | **5,7×** | |

- **Bölüşüm:** `parallelFor(begin, end, fn, grain)` satırları eşit parçalara böler; parça en az `rowGrain` satırdır
  (yaklaşık 32 bin "iş birimi"), küçük görüntüde iş parçacığı hiç açılmaz. İç içe çağrı sırayla çalışır.
- **İş parçacığı havuzu:** ilk sürüm her çağrıda 15 `std::jthread` açıp kapatıyordu: çağrı başına ~0,6 ms. Sobel
  9 geçişte bu maliyeti 9 kez öder; 16 iş parçacığında süre 32 ms, hızlanma 1,2× idi. Kalıcı havuzla (işçiler
  `std::condition_variable`'da bekler, boşalan bir sonraki parçayı alır) çağrı başına maliyet ~1 µs; Sobel 6,7 ms.
  Havuz başka bir çağrıyla meşgulse (arayüzde önizleme ile uygulama aynı anda) çağıran geçici iş parçacıkları açar, beklemez.
- **Bellek:** 25 MB'lık yeni bir float tampona ilk yazış 7,8 ms, aynı belleğe yeniden yazış 1,2 ms: işletim sistemi
  sayfaları ilk dokunuşta bağlar ve bu iş çekirdek sayısıyla hızlanmaz. Görüntüler `PixelAllocator` ile ayrılır: serbest
  kalan büyük bloklar (≥ 256 KB, en çok 16 blok / 256 MB) bekletilip aynı boyutta yeni görüntüye verilir. Yeni görüntü
  yine sıfırla başlar; yalnızca bellek yeniden kullanılır.
- **Adım adım** (39 filtrenin toplamı, 16 iş parçacığı): ilk sürüm 706 ms (3,0×) → bellek önbelleği ve seri kalan
  dönüşüm döngüleri (gri, bayt ↔ float, gradyan büyüklüğü) paralel: 542 ms (4,3×) → iş parçacığı havuzu: 433 ms (4,9×)
  → histogram, eşitleme, sepya, çevirme ve 90° döndürme de paralel: 394 ms (5,7×).
- **Seri kalanlar (Amdahl):** Floyd–Steinberg her pikselin hatasını sağ ve alt komşulara taşır: bir sonraki piksel
  öncekini bekler. Bağlı bileşen etiketlemenin birleşim-bul geçişi ve Canny'nin histerezisi (kesin kenardan yığınla
  yayılma) de sıralıdır. Bu kısımlar toplam süreyi sınırlar.

## 7. GUI tasarımı

Faz 5'te yenilendi (tasarım Claude Design'da üç pano olarak hazırlandı: ana pencere, boş durum, renkler ve
bileşenler; sonra Qt'ye aktarıldı):

```text
┌────────────────────────────────────────────────────────────────────────────────┐
│ ImageLab Dosya Düzen Görünüm Yardım | örnek.png  Geri al İleri al [Aç][Kaydet] │
├────────────────┬─────────────────────────────────────┬─────────────────────────┤
│ [Filtre ara  ] │                                     │ Histogram [Parl.|RGB]   │
│ v Renk       7 │  ┌───────────────┬───────────────┐  │  ..::|||::..  .:|:.     │
│   Gri tonlama  │  │ Önce          │         Sonra │  │ Ortalama  Std    Aralık │
│   Negatif      │  │               │               │  ├─────────────────────────┤
│  [Sepya      ] │  │    girdi     <│>    sonuç     │  │ Sepya              Renk │
│   Gamma        │  │               │               │  │ Yoğunluk           0,80 │
│ > Geometri   5 │  │               │               │  │ =============o------    │
│ > Bulanık    3 │  └───────────────┴───────────────┘  │ (o) Canlı önizleme      │
│ > Kenar      4 │                                     │ [Varsayılanlar][Uygula] │
│ > Histogram  2 │                                     ├─────────────────────────┤
│                │                                     │ Geçmiş           2 adım │
│                │                                     │ (0) Orijinal            │
│                │                                     │ (1) Parlaklık / Kontrast│
│                │                                     │ (2) Gamma düzeltme      │
│                │                                     │                         │
│ 24 filtre,     │  [Bölünmüş|Yan yana|Tek] - %112 +   │ [Geri al][İleri al]     │
│ 7 kategori     │                                     │                         │
├────────────────┴─────────────────────────────────────┴─────────────────────────┤
│ İpucu / mesaj    x 120, y 48   girdi → sonuç   720 × 480   2 ms   2 adım       │
└────────────────────────────────────────────────────────────────────────────────┘
```

**Özellikler (öncelik sırası)**
1. ✅ Aç / Kaydet (`QFileDialog`) — okuma ve yazma `imglib::load/save` ile.
2. ✅ Sol panel: filtre ağacı, `FilterRegistry`'den otomatik (+ arama kutusu).
3. ✅ Parametre paneli, `ParamSpec`'ten otomatik slider + spinbox / onay kutusu / açılır liste.
4. ✅ Önce / sonra karşılaştırması; canlı önizleme (40 ms gecikmeyle birleştirilir; kapalıyken F5).
5. ✅ **Uygula** → sonuç "güncel resim" olur → filtreler zincirlenir. **Orijinale dön** hepsini geri alır.
6. ✅ Geri al / ileri al + uygulanan adımlar listesi (resim yığını, bellek sınırlı). — Faz 5
7. ✅ Durum çubuğu: boyut, kanal, işlem süresi (`std::chrono`), adım sayısı.
8. ✅ Arka planda işleme (`QtConcurrent::run` + `QFutureWatcher`) → büyük resimde pencere donmaz. — Faz 5
9. ✅ Histogram widget'ı (`QPainter`), sürükle-bırak, zoom. — Faz 5
10. ✅ Özel 3×3 çekirdeğin dokuz ağırlığı alt alta kaydırıcı yerine 3 × 3 kutu ızgarası olarak. — Faz 5

Faz 3'te ayrıca: **tarif kaydet / uygula** (CLI ile aynı biçim; GUI sonucu = CLI sonucu, bayt bayt), yapay **örnek görüntü**,
otomatik kontrol için komut satırı seçenekleri (`--sample --apply --filter --recipe --save --save-recipe --screenshot`),
Qt'nin hazır metinleri için Türkçe çeviri (`qtbase_tr.qm`).

Faz 5'te:
- **Geçmiş** (`History`): orijinal + her adımın tarifi ve sonucu. Geri al / ileri al, listeden bir adıma atlama;
  geri alınanlar yeni adım uygulanana kadar silinmez. Ara sonuçlar bellek sınırını (varsayılan 512 MiB) aşarsa
  eskiler atılır ve gerekince tariften yeniden hesaplanır (orijinal ve o anki görüntü hiç atılmaz).
- **Arka planda önizleme** (`Previewer`, Qt Concurrent): yalnızca en son istek hesaplanır, aradakiler atlanır;
  200 ms'den uzun süren hesapta "Hesaplanıyor…" etiketi ve kayan çubuk görünür. Hatalar sonuç olarak gelir.
- **Karşılaştırma:** bölünmüş (sürüklenen çizgi; solda girdi, sağda sonuç), yan yana, tek (basılı tutunca girdi);
  kısayollar B / Y / T, seçim hatırlanır. Sonucun boyu değişirse bölünmüş yerine yan yana gösterilir.
  Ortak yakınlaştırma (%5 – %3200, imlecin altındaki nokta yerinde kalır), yüzen araç çubuğu (dar pencerede yalnız simge).
- **Histogram:** sonuç dolu alan + girdi çizgi; RGB kipinde kanallar "ekran" karışımıyla; log ölçeği. Tek dev tepe
  geri kalanı ezmesin diye ölçek üst sınırı sıfır olmayan kutuların %95'lik değerinin 2,2 katı ("tepeler kırpıldı").
  Altında ortalama (girdiye göre farkı), standart sapma, aralık.
- **Karşılama ekranı:** bırakma alanı (dosya sürüklenince vurgulanır), örnek görüntü, son açılan 5 dosya
  (silinmişler gösterilmez), kısayollar. **Filtre paneli:** kategori başına filtre sayısı (aramada eşleşen sayısı),
  açık bırakılan kategoriler hatırlanır. **Durum çubuğu:** imlecin altındaki piksel (girdi → sonuç, renk örneğiyle),
  boyut (değişirse "A → B"), süre, adım.
- **Tema** (`Theme`): koyu, tonsuz gri zeminler (görüntünün renkleri çevreden etkilenmesin), tek vurgu rengi;
  panel zeminine karşıtlık: ana yazı 15:1, ikincil 7:1, en soluk okunur yazı 5,5:1. Simgeler kodla çizilir (her ölçekte
  keskin, ek dosya yok). Klavye odak halkası yalnızca klavyeyle gelince; panel kaydırılırken odakta olmayan
  kaydırıcı tekerlekle değişmez; geri alınan adım yalnız renkle değil eğik yazıyla da ayrılır.
- **Ayarlar** `QSettings` (INI): `%APPDATA%\ImageLab\ImageLab.ini`. Komut satırına `--compare` ve `--settings-dir`.

Kod: `apps/gui/` → `imagelab_gui` statik kütüphanesi (`MainWindow`, `ParamPanel`, `ImageView`, `HistogramView`,
`History`, `Previewer`, `EmptyState`, `Theme`, `Widgets`, `Delegates`, `QtBridge`) + ince `main.cpp`. Arayüz testleri
(`tests/test_gui.cpp`, Qt Test) bu kütüphaneye bağlanır ve pencereyi ekransız sürer.

**Qt ↔ imglib köprüsü** (tek dosyada, `QtBridge.cpp`):

```cpp
QImage toQImage(const imglib::Image& img) {
    const auto fmt = img.channels() == 1 ? QImage::Format_Grayscale8
                   : img.channels() == 3 ? QImage::Format_RGB888
                                         : QImage::Format_RGBA8888;
    return QImage(img.row(0), img.width(), img.height(),
                  img.width() * img.channels(), fmt).copy();  // .copy(): derin kopya, ömür sorunu yok
}

// Dosya yolu: imglib::load(std::filesystem::path(qtPath.toStdWString()));  → Türkçe karakterli yollar çalışır
```

## 8. Komut satırı aracı

```text
imglib-cli foto.jpg -o sonuc.png -f grayscale -f "gaussian sigma=2" -f sobel
imglib-cli --list                                      # filtreler + parametreleri
imglib-cli foto.jpg -o sonuc.png --recipe zincir.txt   # tarif dosyası (GUI'den de kaydedilebilir)
imglib-cli foto.jpg --bench                            # her filtre: 1 ve N iş parçacığıyla süre, hızlanma (Faz 6)
imglib-cli --bench -f "median radius=3" --repeat 5     # yalnız verilen adımlar; girdi yoksa 1920×1080 yapay görüntü
imglib-cli foto.jpg -f canny --threads 4 -o k.png      # iş parçacığı sayısı (0 = otomatik)
```

Adım sözdizimi: `<filtre> anahtar=değer ...` (boşluksuz `=`, ondalık ayırıcı nokta). Zincir çalışırken her adımın süresi zaten yazdırılır.

Filtre adları `Filter::id()`'den gelir: CLI ve GUI aynı registry'yi kullanır, iş iki kez yazılmaz.

## 9. Test planı

Özellik tabanlı testler — beklenen çıktıyı elle hesaplamaya gerek yok:

- `invert(invert(a)) == a`
- `flipH(flipH(a)) == a`; 4 kez `rotate90` == `a`
- Tek renk resme blur / median → resim değişmez
- Düz resimde Sobel → her piksel 0
- Gri resme `grayscale` → değişmez
- PPM / BMP: kaydet → oku → bit bit aynı (tek **ve** çift genişlik → BMP satır dolgusu testi)
- `resize` sonrası boyut doğru; 1×1 resim çökmez
- Histogram toplamı == `w × h`
- Elle hesaplanmış küçük örnek: 3×3 resim + bilinen çekirdek → beklenen değer
- Hatalı girdi → exception: `sigma ≤ 0`, olmayan dosya, bozuk başlık
- Simülasyon taramaları (`tests/sim/`, final kontrolü): gerçek programlar arka planda binlerce kez çalışır. Kapsam: uç
  parametreler, bozuk dosyalar, ekransız arayüz = komut satırı

## 10. Yol haritası

| Faz | İş | Bitti sayılır | Tahmini |
|---|---|---|---|
| **0** ✅ | Kurulum (§2) · klasör adını düzelt · `git init` · CMake iskeleti (lib + cli + gui + tests) | VS Code'dan derleniyor, boş Qt penceresi açılıyor, boş test geçiyor | 1 gün |
| **1** ✅ | `BasicImage<T>` · PPM/PGM/BMP okuma-yazma · stb ile PNG/JPG | `imglib-cli a.jpg -o b.png` çalışıyor, roundtrip testleri yeşil | 2–3 gün |
| **2** ✅ | Nokta işlemleri · geometri · LUT · `Filter` / `FilterRegistry` / `Pipeline` (kütüphane tarafı) · CLI `-f` / `--list` / `--recipe` | Hepsi CLI'dan çalışıyor, testli | 2–3 gün |
| **3** ✅ | GUI: aç, filtre ağacı + arama, otomatik parametre paneli, önce/sonra, canlı önizleme, **Uygula** ile zincirleme, kaydet, tarif kaydet/uygula · Qt Test arayüz testleri | **İlk demo edilebilir sürüm** | 3–4 gün |
| **4** ✅ | `Kernel` + konvolüsyon + `BorderMode` · box (kayan toplam) / Gauss (ayrılabilir) · keskinleştirme + unsharp · median (Huang) · Sobel / Prewitt / Laplace / kabartma · histogram + eşitleme + otomatik kontrast · özel 3×3 çekirdek (12 yeni filtre) | Yeni filtreler GUI'de kendiliğinden görünüyor | 3–5 gün |
| **5** ✅ | Geri/ileri al + adım listesi · arka plan işleme · süre ölçümü · histogram widget · sürükle-bırak · yakınlaştırma · yeni arayüz tasarımı (koyu tema, bölünmüş karşılaştırma, karşılama ekranı, son açılanlar) | Akıcı, cilalı uygulama | 2–3 gün |
| **6** ✅ | Otsu + uyarlamalı eşik · bağlı bileşen → hazır zincirler (belge tarama, nesne sayma) · Canny · Hough · bilateral · serbest döndürme · morfoloji · HSV · gürültü · Floyd–Steinberg · mozaik · vinyet (15 yeni filtre, toplam 39) · çok çekirdek (iş parçacığı havuzu, piksel belleği önbelleği, `--bench`) · 20 örnek görüntü (`samples/`, `tools/gen_samples.cpp`) | Belge tarama ve nesne sayma tek tıkla çalışıyor | esnek |
| **7** ✅ | README · rapor (`docs/RAPOR.md`) · ekran görüntüleri · uygulama simgesi ve sürüm bilgisi · dağıtım scripti (`scripts/deploy.ps1`) | Başka PC'de çalışan zip | 1–2 gün |

Tahminler kabaca, günde 2–3 saat çalışmaya göre.

**Kurallar**
- GUI erken gelir (Faz 3): sonraki her filtre arayüzde kendiliğinden görünür, entegrasyon sorunu sona kalmaz.
- Faz 3'ten sonra elde **her zaman** çalışan bir sürüm olur. Süre biterse bonus kesilir, demo bozulmaz.
- Her çalışan adımda küçük bir commit.
- Ekip projesiyse: bir kişi `imglib`, bir kişi GUI. Aradaki sözleşme `Filter` API'si (§5.4) — ona önce birlikte karar verin.

## 11. Notu yükselten C++ konuları

| C++ konusu | Projede nerede |
|---|---|
| Sınıf, kapsülleme, `const` doğruluğu | `BasicImage<T>` |
| Kalıtım, sanal fonksiyon, `override` / `final` | `Filter` alt sınıfları |
| Şablonlar (+ C++20 concept) | `BasicImage<T>`, `clampTo<T>()` |
| RAII, Rule of Zero, move semantiği | `std::vector` tamponlu resim, `std::unique_ptr<Filter>` |
| STL | `vector`, `array` (LUT), `map`, `<algorithm>` (`nth_element`, `transform`), `std::function`, lambda |
| Hata yönetimi | `IOError : std::runtime_error`, `std::invalid_argument` |
| Modern standart kütüphane | `std::filesystem`, `std::chrono`, `std::jthread`, `std::mutex` + `std::condition_variable` (iş parçacığı havuzu), `thread_local`, `std::atomic` |
| Özel ayırıcı (allocator) | `PixelAllocator<T>`: `std::vector`'ün ayırıcısı, büyük blokları yeniden kullanır (`memory.hpp`) |
| Tasarım desenleri | Strategy (`Filter`), Factory/Registry, Composite (`Pipeline`), Memento (geri al) |
| Mühendislik | CMake, birim testi, katmanlı mimari, git geçmişi |

## 12. Tuzaklar ve çözümleri

| Tuzak | Çözüm |
|---|---|
| Klasör adı `ımage_lab` (Türkçe **ı**) | ✅ Klasör `ImageLab` oldu. ASCII dışı yol bazı derleme / deploy araçlarında sorun çıkarabilir |
| Türkçe metinler (`"Bulanıklaştırma"`, `"σ"`) bozuk görünür | Kaynakları UTF-8 kaydet. GCC zaten UTF-8 okur; MSVC BOM'suz dosyayı sistem kod sayfasıyla (1254) okur → `/utf-8` bayrağı (CMake'te hazır) |
| Qt yolunu `toStdString()` (UTF-8) ile `fopen` / `stbi_load`'a verirsen `fotoğraf.jpg` açılmaz | API `std::filesystem::path` alsın; `std::ifstream` ile oku → `stbi_load_from_memory`; Qt'de `QString::toStdWString()` |
| `uint8_t` taşması (250 + 10 = 4) | Hesabı `int` / `float`'ta yap, sonra `std::clamp(v, 0, 255)` |
| Konvolüsyonda kenar pikselleri dizi dışına taşar | `BorderMode` (clamp / reflect / zero) ile güvenli piksel okuma |
| BMP: satırlar **alttan üste**, her satır 4 byte'a hizalı, renk sırası **BGR** | Başlığı alan alan oku (struct packing'e güvenme), dolgu byte'larını atla |
| `QImage` tamponu paylaşır → resim silinince çökme | `.copy()`; `bytesPerLine = width × channels` |
| Statik kütüphanede kendini kaydeden global nesneleri linker atar | Açık `registerBuiltinFilters()` fonksiyonu, `main`'de çağır |
| Yavaşlık | **Release** derle; sıcak döngüde `at()` yerine `row()`; ayrılabilir Gauss (O(k²) → O(2k)); nokta işlemlerinde LUT |
| Büyük resimde pencere donar | `QtConcurrent::run` ile arka planda işle |
| Çok çekirdekte hafif filtreler hızlanmıyor (1,0–1,5×) | Her çağrıda iş parçacığı açmak ~0,6 ms: kalıcı havuz. Yeni büyük bellek ilk yazışta yavaş (sayfa hatası): blok önbelleği. Kalan seri döngüler (gri, float dönüşümü, histogram) satır satır paralel |
| Uygula'dan sonra Kaydet, filtreyi bir kez daha uygulayıp kaydediyordu (canlı önizleme yeni girdide yeniden hesaplanıyordu) | Uygula'dan sonra önizleme bekletilir; ayar, filtre seçimi, F5 ya da başka bir adıma gitmek bitirir. Arayüz testi: `applyThenSaveDoesNotApplyTwice` |
| Geri al → İleri al ya da tarif sonrası Kaydet yine iki kez uyguluyordu; sahipsiz kalan arka plan hesabı bekletilen önizlemeyi başlatıyordu | ✅ Son adım paneldeki filtre ve ayarlarsa önizleme bekletilir; yalnızca bu girdi ve bu filtre için süren hesap beklenir. Testler: `redoAndRecipeDoNotApplyTwice`, `orphanedBackgroundPreviewIsNotSaved` |
| Renkli sonuç `.pgm` adıyla kaydedilince renkli PPM (P6) yazılıyordu | ✅ PNM türünü uzantı belirler; renkli → gri BT.601 ile. Test: `PNM.ExtensionDecidesGrayOrColor` |
| Küçük bozuk dosyalar dev görüntülere "çözülüyor" ya da dev bellek ayırtıyordu (TGA sanılan 49 baytlık PPM → 13621×12320; 766 baytlık JPEG → 13000×13000; 19 baytlık PNM başlığı → 486 MB) | ✅ stb'de yalnızca PNG, JPEG ve BMP açık. Çözmeden önce boyut sınırlara sığmalı, veri de boyuta yetmeli: PNM ve BMP'de bayt sayısı, PNG'de deflate en çok 1032 kat açar, JPEG'de blok başına en az 1 bit. Bozuk dosya taraması: `tests/sim/corrupt_files.py` |
| Geri al geçmişi bellek yer (12 MP RGB ≈ 36 MB / adım) | Geçmişi ~10–20 adımla sınırla |
| Hocanın PC'sinde exe açılmıyor | ✅ `scripts/deploy.ps1`: `windeployqt` (Qt DLL'leri + eklentiler) + MSYS2'den gelen bağımlı DLL'ler (`libstdc++`, `libgcc`, ICU…, `objdump` ile özyinelemeli taranır) exe yanına kopyalanır; eksik DLL ya da pencere eklentisi paket çalıştırılmadan bulunur; duman testi paketi PATH'te MSYS2 yokken dener; README zip'in önce çıkarılmasını söyler |
| Yan yana kipte uzun sonuç başlığı sağdan kesiliyordu ("… Otsu eşiği 117 ·") | ✅ `CaptionLabel`: sığmayan kısım "…" ile kısalır, tamamı ipucunda. Arayüz testi: `longCanvasTitleIsElided` |

## 13. Teslim paketi

- ✅ Kaynak kod + `README.md`: kurulum, derleme adımları, kullanım, ekran görüntüleri
- ✅ Rapor ([docs/RAPOR.md](docs/RAPOR.md)): mimari diyagramı; her algoritma için kısa açıklama + formül + önce/sonra görseli
  (`docs/img/`); performans tablosu; testler; bulunan hatalar ve dersler; bilinen sınırlar
- ✅ Dağıtım scriptiyle hazırlanmış, başka PC'de çalışan `.zip`: `scripts\deploy.ps1` → `dist\ImageLab-0.1.0-win64.zip`
- ✅ Demo senaryosu (~3 dk, raporda §15): fotoğraf aç → gri → Gauss → Canny → geçmişte gez; belge fotoğrafını tek tıkla
  tara; masadaki paraları say; gürültülü fotoğrafı medyanla temizle; aynı tarifi komut satırında çalıştır
