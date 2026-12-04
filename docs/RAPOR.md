# ImageLab — Proje Raporu

Bu projede üç parça var: C++20 ile sıfırdan yazılmış görüntü işleme kütüphanesi **imglib**, onu kullanan Qt 6 masaüstü
uygulaması **ImageLab** ve komut satırı aracı **imglib-cli**.
Sürüm 0.1.0, Aralık 2026. Kaynak: <https://github.com/ayberkyalcinsoy-beep/ImageLab>

![ImageLab ana penceresi](img/arayuz.png)
*Sisli göl fotoğrafına otomatik kontrast uygulanmış hali: tonlar 121–206 aralığından 0–255'e gerildi. Bölünmüş karşılaştırmada
çizginin solunda girdi, sağında sonuç var. Solda filtre ağacı, sağda histogram, ayarlar ve geçmiş duruyor.*

## 1. Özet

Kullanıcı bir görüntü açar, filtreyi ve ayarlarını seçer, sonucu girdinin yanında hemen görür. Beğendiği adımı uygular,
sonraki filtre o sonucun üzerine çalışır, en sonda sonucu kaydeder.

**Görüntü işleme kodunun tamamı bu projede yazıldı.** OpenCV kullanılmadı. Qt'nin hazır görüntü işlevleri de
(`QImage::scaled`, `convertToFormat(Grayscale8)` …) kullanılmadı; Qt yalnızca pencere, düğme ve görüntüyü ekranda göstermek
için var. Dışarıdan gelen kod iki tane: PNG/JPEG kodlayıcısı **stb** (tek başlık dosyası, kamu malı) ve testler için
**GoogleTest**.

Projede neler var:

- **39 filtre, 10 kategoride.** Nokta işlemleri, geometri, bulanıklaştırma, keskinleştirme, kenar bulma (Canny ve Hough dahil),
  histogram, bölütleme (Otsu, uyarlamalı eşik, morfoloji, bağlı bileşenler), efektler ve özel 3×3 çekirdek.
- **İki hazır zincir.** *Belge tarama* gölgeli sayfa fotoğrafını siyah-beyaz taramaya çevirir. *Nesne sayma* masadaki
  paraları sayar ve "11 nesne bulundu" yazar.
- **Ortak kayıt defteri.** Arayüz ve komut satırı filtreleri aynı tanımdan gösterir, bu yüzden yeni filtre eklerken arayüz
  koduna dokunulmaz. Arayüzde kaydedilen tarif, komut satırında bayt bayt aynı sonucu verir.
- **Çok çekirdek.** 16 iş parçacığında 39 filtrenin toplam süresi 5,7 kat kısalır (medyanda 11,4 kat). Sonuç, iş parçacığı
  sayısından bağımsızdır.
- **173 otomatik test ve simülasyon taramaları.** Release ve Debug derlemeleri `-Wall -Wextra -Wpedantic` ile uyarı vermeden
  derlenir. Arka planda çalışan taramalar uygulamayı 14 000'den fazla kez, binlerce bozuk dosya ve uç ayarla çalıştırır (§11).
- **Kurulumsuz paket.** Zip açılır ve `ImageLab.exe` çalışır; MSYS2 ya da Qt kurmak gerekmez.

| | |
|---|---|
| Kaynak kod (boş olmayan satır) | ≈ 14 650 satır C++: kütüphane 4534 · uygulamalar 5372 · testler 3326 · araçlar 1419. Ayrıca 630 satır Python (tarama betikleri) |
| Testler | 160 GoogleTest (47 grup) · 12 komut satırı · 33 arayüz testi (Qt Test; ctest'te toplam 173 girdi) · 3 simülasyon taraması |
| Örnek görüntüler | 20 tane, `samples/` içinde, hepsi kodla çizildi (`tools/gen_samples.cpp`) |
| Araçlar | GCC 16.2 (MSYS2 UCRT64) · CMake 4.5 + Ninja · Qt 6.12 · GoogleTest 1.17 · C++20 |
| Geliştirme | 8 faz (0–7), her faz ayrı commit ([PLAN.md](../PLAN.md) §10) |

## 2. Mimari

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 420}}}%%
flowchart TB
    gui["<b>ImageLab</b><br/>Qt 6 arayüz"]
    cli["<b>imglib-cli</b><br/>komut satırı"]
    subgraph lib["imglib (Qt'siz)"]
        api["<b>Filtre API'si</b><br/>Filter, Registry<br/>Pipeline, tarif"]
        io["<b>io</b><br/>BMP, PGM, PPM<br/>PNG, JPEG"]
        ops["<b>ops</b><br/>39 filtrenin<br/>algoritmaları"]
        core["<b>çekirdek</b><br/>BasicImage<br/>PixelAllocator<br/>parallelFor"]
    end
    tests["<b>tests</b><br/>GoogleTest<br/>Qt Test"]
    gui --> api
    gui --> io
    cli --> api
    cli --> io
    api --> ops
    ops --> core
    io --> core
    lib <-.- tests
```

**Bağımlılık kuralları**

1. `imglib` hiçbir Qt başlığı içermez, arayüz olmadan derlenir. Komut satırı aracı ve testler yalnızca bu kütüphaneyi kullanır.
2. Arayüz görüntü işlemez; kütüphaneyi çağırır ve sonucu gösterir. `imglib::Image` ile `QImage` arasındaki dönüşüm tek bir
   dosyada yapılır (`QtBridge.cpp`) ve derin kopya alır.
3. Yeni filtre için kütüphanede tek bir tanım yazmak yeter. Arayüzdeki ağaç, ayar paneli, `--list` çıktısı ve tarifler onu
   kendiliğinden tanır (açık/kapalı ilkesi).

| Klasör | İçerik |
|---|---|
| `lib/` | Kütüphane: `Image`, `memory`, `parallel`, `Kernel`, `io/`, `Filter`, `FilterRegistry`, `Pipeline`, `ops/` (7 modül), `builtin_filters.cpp` |
| `apps/cli/` | `imglib-cli` |
| `apps/gui/` | `imagelab_gui` kütüphanesi (11 bileşen) ve ince `main.cpp`; çıktısı `ImageLab.exe` |
| `tests/` | GoogleTest, Qt Test ve komut satırı testleri; `tests/sim/`: simülasyon taramaları (Python, §11) |
| `tools/` | Örnek görüntü üreticisi (`gen_samples.cpp`) ve simge üreticisi (`make_icon.cpp`) |
| `samples/`, `docs/`, `scripts/` | Deneme görüntüleri; bu rapor ve görselleri; dağıtım scripti |

## 3. Görüntü modeli ve bellek

```cpp
template <class T>
concept PixelType = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

template <PixelType T>
class BasicImage {
public:
    BasicImage(int width, int height, int channels, T fill = T{}); // geçersiz boyut → std::invalid_argument
    int width() const noexcept;  int height() const noexcept;  int channels() const noexcept; // 1–4
    T* row(int y) noexcept;                  // sıcak döngüler: satırın başı
    T& at(int x, int y, int c = 0) noexcept; // Debug'da sınır kontrolü
    friend bool operator==(const BasicImage&, const BasicImage&) = default;
private:
    int w_ = 0, h_ = 0, ch_ = 0;
    std::vector<T, PixelAllocator<T>> px_;   // satır satır, kanallar yan yana: RGBRGB…
};
using Image  = BasicImage<std::uint8_t>;     // dosyalar, filtrelerin girdisi ve çıktısı
using ImageF = BasicImage<float>;            // ara hesap: konvolüsyon, türev
```

- **Tek düz dizi.** `row(y)` bir satırı tek bir gösterici olarak verir. İç döngüler düz bellek üzerinde döner, böylece
  derleyici onları vektörleştirebilir.
- **Kopyalama ve taşıma.** Kopyalama `std::vector`'den gelir. Taşıma elle yazıldı: taşınan nesne tutarlı biçimde 0×0 boş
  görüntü olarak kalır, boyutlarla dizi arasında uyumsuzluk oluşmaz.
- **Üst sınırlar.** Kenar başına en çok 32 768 piksel ve toplam 2²⁹ eleman (8 bit RGB'de yaklaşık 180 MP). Bozuk bir dosya
  başlığı ya da yanlışlıkla verilen dev bir boyut, belleğe dokunulmadan reddedilir.
- **Ara hesaplar float'ta.** Konvolüsyon ve türevler `ImageF` üzerinde hesaplanır, en sonda yuvarlanıp 0–255'e kırpılır.
  Böylece `uint8_t` taşması olmaz (250 + 10, 4'e dönmez).
- **Kenar modu** (`BorderMode`). Görüntünün dışına taşan komşu üç yoldan biriyle okunur: *uzat* (en yakın kenar pikseli),
  *yansıt* ya da *sıfır*. Karar her pikselde yeniden verilmez, önceden hesaplanmış bir indeks tablosundan okunur.
- **`PixelAllocator`** (`memory.hpp`), `std::vector` için yazılmış özel bir ayırıcıdır. Neden gerektiği ölçümle görüldü:
  25 MB'lık yeni bir tampona ilk yazış 7,8 ms, aynı belleğe ikinci yazış 1,2 ms sürüyor. İşletim sistemi sayfaları ilk
  dokunuşta bağlıyor ve bu iş çekirdek sayısıyla hızlanmıyor. Ayırıcı serbest kalan büyük blokları (256 KB ve üstü; en çok
  16 blok ya da 256 MB) bekletir ve aynı boyutta yeni bir görüntü istendiğinde onları geri verir. Bloklar 64 bayta hizalıdır.
  Yeni görüntü yine istenen değerle (varsayılan 0) doldurulur; yeniden kullanılan yalnızca bellektir.

## 4. Dosya biçimleri

| Biçim | Okuma | Yazma | Kod |
|---|---|---|---|
| PNG, JPEG | stb_image | stb_image_write (JPEG kalitesi 1–100) | `io/stb.cpp` |
| BMP | 8, 24 ve 32 bit, sıkıştırmasız (1, 4, 16 bit ve OS/2 başlığı stb'ye bırakılır) | 24 bit; gri görüntü 8 bit paletli | `io/bmp.cpp`, elle yazıldı |
| PGM / PPM | P2, P3, P5, P6 | `.pgm` her zaman P5 (gri), `.ppm` her zaman P6 (renkli), `.pnm` kanala göre | `io/pnm.cpp`, elle yazıldı |

- Okurken biçim dosyanın ilk baytlarına bakılarak anlaşılır, uzantı yanlış olsa da dosya açılır. Yazarken biçimi uzantı belirler.
  Renkli bir sonuç `.pgm` adıyla kaydedilirse gri tonlama filtresiyle aynı BT.601 formülüyle griye çevrilir. Gri bir sonuç
  `.ppm` adıyla kaydedilirse değer üç kanala yazılır.
- **Bozuk dosyalara karşı.** stb'de yalnızca PNG, JPEG ve BMP çözücüleri derlenir. TGA gibi imzası olmayan bir biçim açık
  kalsaydı, rastgele bir dosya ona benzeyip dev bir görüntüye "çözülebilirdi". Pikseller çözülmeden ve bellek ayrılmadan
  önce başlığa iki şey sorulur: boyut sınırlara (§3) sığıyor mu, dosyadaki veri bu boyuta yetiyor mu? İkinci soru gerekli,
  çünkü stb belleği veriye bakmadan ayırır, eksik veriyi de sıfırla (JPEG'de griyle) doldurur. Veri biçime göre ölçülür:
  - PNM ve BMP'de piksel baytları doğrudan sayılır (stb'ye bırakılan BMP türlerinde de).
  - PNG'de IDAT parçalarının uzunlukları toplanır. Deflate en çok 1032 kat açabildiği için toplamın 1032 katı, piksel
    verisine yetmelidir.
  - JPEG'de her 8×8 blok en az 1 bit tutar, bu yüzden dosya w·h/512 bayttan küçük olamaz. Kesik ama işe yarar dosyalar
    açılabilsin diye iki kat pay bırakılır.

  Bozuk dosya taraması (§11) 8771 bozuk dosyada bu kuralları sınar.
- Dosya önce `std::ifstream` ile belleğe okunur, sonra çözülür. Yol `std::filesystem::path` olarak tutulduğu için
  `kış_manzarası.jpg` gibi Türkçe karakterli adlar Windows'ta da açılır; UTF-8 metinle çağrılan `fopen` bunları açamazdı.
- BMP'nin üç tuzağı var: satırlar alttan üste yazılır, her satır 4 bayta tamamlanır, renk sırası BGR'dir. Başlık alan alan
  okunur, struct paketlemesine güvenilmez. Testler tek ve çift genişlikte kaydedip geri okur.
- Okunan görüntüler 1 (gri) ya da 3 (RGB) kanallıdır; saydam (RGBA) dosyalar beyaz zemine oturtulur. Filtreler 2 ve 4 kanalı
  da işler ve alfa kanalı renk işlemlerinden etkilenmez, ama dosyadan alfa okunmaz (§13).

## 5. Filtre API'si

```cpp
struct ParamSpec {                      // arayüz bu tanımdan kaydırıcı / kutu / liste üretir
    std::string key;                    // "sigma": komut satırında ve tarifte kullanılan ad
    std::string label;                  // "Sigma (σ)": arayüzde görünen ad
    ParamKind kind;                     // Real, Int, Bool, Choice
    double min, max, def, step;
    std::vector<std::string> choices;   // Choice: indeks → görünen ad
    std::string grid; int row, column;  // isteğe bağlı ızgara düzeni (3×3 çekirdek)
};

class Filter {                                      // Strategy + NVI
public:
    const FilterInfo& info() const noexcept;        // kimlik, ad, kategori, açıklama, parametreler
    Params resolve(const Params& given) const;      // eksiklere varsayılan; aralık dışı → invalid_argument
    FilterOutput run(const Image& src, const Params& p = {}) const;   // önce resolve, sonra process
protected:
    virtual FilterOutput process(const Image& src, const Params& p) const = 0;
};
```

- **NVI (sanal olmayan arayüz).** `run()` sanal değildir: parametreleri doğrular, sonra korumalı `process()`'i çağırır.
  Böylece doğrulama 39 filtrenin her birinde ayrı ayrı değil, tek bir yerde yapılır. Hatalı bir değerin mesajında filtrenin ve
  parametrenin adı yazar.
- **`FilterOutput`.** Görüntünün yanında isteğe bağlı bir mesaj da döndürür ("Otsu eşiği: 117", "11 nesne bulundu"). Bu mesaj
  arayüzde başlıkta ve ayar kartında, komut satırında ise adımın süresinin yanında görünür.
- **`FilterRegistry`** (Factory ve Registry desenleri). Kimlikten filtreye ulaşmayı ve kategoriye göre listelemeyi sağlar.
  Yerleşik filtreler `registerBuiltinFilters()` ile açıkça kaydedilir. Statik kütüphanede kendini kendiliğinden kaydeden
  global nesneler olsaydı, bağlayıcı (linker) onları atabilirdi.
- **`Pipeline`** (Composite deseni). Adımları zincirler, her adımın süresini ve mesajını raporlar. Zincirin metin biçimine
  **tarif** denir:

  ```text
  gaussian sigma=1.5          # her satır bir adım, '#' sonrası yorum
  grayscale
  canny sigma=1.4 low=40 high=100
  ```

  Sayılar yerel ayardan bağımsız yazılır; Türkçe Windows'ta da ondalık ayırıcı noktadır. Arayüzün geçmişi tarif olarak
  kaydedilebilir ve `imglib-cli --recipe` aynı tariften bayt bayt aynı görüntüyü üretir (arayüz testi
  `savedResultMatchesRecipe`).

Yeni bir filtre eklemek tek bir tanımdan ibarettir. `builtin_filters.cpp`'den bir örnek:

```cpp
define(r, {"sharpen", "Keskinleştir", kSharpen,
           "3×3 çekirdek: merkez 1 + 4a, dört komşu −a. Kenarlardaki geçişi sertleştirir; a = 0 görüntüyü değiştirmez.",
           {ParamSpec::real("amount", "Miktar (a)", 0.0, 5.0, 1.0, 0.1)}},
       [](const Image& src, const Params& p) { return result(ops::sharpen(src, paramReal(p, "amount"))); });
```

Arayüz bu tanımdan, ağaçta "Keskinleştirme" altına bir satır ve ayar kartına bir kaydırıcıyla bir sayı kutusu ekler. Komut
satırında `-f "sharpen amount=1.5"` doğrudan çalışır.

## 6. Algoritmalar

Bütün işlemler `imglib::ops` içinde saf fonksiyonlardır: girdiyi değiştirmez, yeni bir görüntü döndürür. Bu yüzden test etmek
ve zincirlemek kolaydır. Bu bölümdeki görsellerin hepsi `samples/` klasöründeki görüntülerden `imglib-cli` ile üretildi.

### 6.1 Nokta işlemleri

Bu işlemlerde her çıktı pikseli yalnızca aynı konumdaki girdi pikseline bağlıdır. Çoğu işlem 256 elemanlı bir arama tablosu
(LUT, `std::array<uint8_t, 256>`) kullanır: her olası bayt değerinin sonucu bir kez hesaplanır, sonra her piksel için tek bir
dizi okuması yapılır.

| İşlem | Formül |
|---|---|
| Gri tonlama (ITU-R BT.601) | $Y = 0.299R + 0.587G + 0.114B$ |
| Negatif | $p' = 255 - p$ |
| Parlaklık / kontrast | $p' = c\thinspace (p - 127.5) + 127.5 + b$ (kontrast orta griden gerilir; $c = 1$ değiştirmez) |
| Gamma | $p' = 255\thinspace (p/255)^{1/\gamma}$ ($\gamma > 1$ aydınlatır) |
| Eşikleme | $Y \ge t$ ise $p' = 255$, değilse $0$ |
| Posterleştirme ($L$ seviye) | $k = \lfloor pL/256 \rfloor$, $p' = \mathrm{round}(255k/(L-1))$ |
| Ton / doygunluk (HSV) | $h' = (h + \Delta h) \bmod 360$, $s' = \min(1, k_s s)$, $v' = \min(1, k_v v)$ |

Sepya klasik matrisle hesaplanır; sonuç 255'e kırpılır, ardından özgün renkle karıştırılır:
$p' = p + m\thinspace (\mathrm{sepya}(p) - p)$. Burada $m = 0$ görüntüyü değiştirmez, $m = 1$ tam sepyadır.

```math
\begin{pmatrix} R' \\ G' \\ B' \end{pmatrix} =
\begin{pmatrix} 0.393 & 0.769 & 0.189 \\ 0.349 & 0.686 & 0.168 \\ 0.272 & 0.534 & 0.131 \end{pmatrix}
\begin{pmatrix} R \\ G \\ B \end{pmatrix}
```

RGB'den HSV'ye gidip geri dönmek kayıpsızdır, yani $(0, 1, 1)$ ayarı görüntüyü değiştirmez (test `Hsv.RoundTripIsLossless`).

![HSV ton döndürme](img/renk.jpg)

### 6.2 Geometri

- **Çevirme, 90° döndürme, kırpma.** Yalnızca indeksler yer değiştirir, örnekleme yapılmaz, bu yüzden kayıpsızdır.
  Görüntüyü 4 kez 90° döndürmek aynı görüntüyü verir (test).
- **Yeniden boyutlandırma.** Hedef pikselin merkezi kaynağa eşlenir: $x_s = (x + 0.5)\thinspace W_s/W_h - 0.5$. En yakın komşu
  yönteminde $\lfloor (x + 0.5)\thinspace W_s/W_h \rfloor$ pikseli alınır. Bilineer yöntemde dört komşunun ağırlıklı ortalaması
  kullanılır:

  ```math
  p' = (1-f_x)(1-f_y)\,p_{00} + f_x(1-f_y)\,p_{10} + (1-f_x)f_y\,p_{01} + f_x f_y\,p_{11}
  ```

  Sütunların komşu indeksleri ve ağırlıkları her satırda yeniden hesaplanmaz, bir kez tabloya alınır.
- **Serbest açıyla döndürme (ters eşleme).** Her hedef piksel için kaynaktaki karşılığı bulunur ve bilineer olarak örneklenir.
  Böylece hedefte boşluk kalmaz; ileri eşlemede ise delikler oluşurdu.

  ```math
  \begin{pmatrix} x_s \\ y_s \end{pmatrix} =
  \begin{pmatrix} \cos\theta & \sin\theta \\ -\sin\theta & \cos\theta \end{pmatrix}
  \begin{pmatrix} x - c'_x \\ y - c'_y \end{pmatrix} + \begin{pmatrix} c_x \\ c_y \end{pmatrix}
  ```

  Tuval genişletilirse yeni boyut $W' = \lceil W\lvert\cos\theta\rvert + H\lvert\sin\theta\rvert \rceil$ ve
  $H' = \lceil W\lvert\sin\theta\rvert + H\lvert\cos\theta\rvert \rceil$ olur. Örneğin 480 × 320 bir görüntü 20°'de
  561 × 465'e çıkar. Kaynağın dışına düşen yerler arka plan rengini alır; alfa kanalı varsa o yerler saydam olur.

![Serbest açıyla döndürme](img/dondurme.jpg)

**Küçültürken örtüşme (aliasing).** Bilineer örnekleme yalnızca dört komşuya bakar. %37'ye küçültürken aradaki piksellerin
çoğu hiç hesaba katılmaz ve ince desenler sahte halkalara dönüşür. Çözüm, küçültmeden önce alçak geçiren bir süzgeç
uygulamaktır (kabaca $\sigma \approx 0.5/\text{ölçek}$). Aşağıdaki görselde test desenine (zone plate) önce Gauss
σ = 1,5 uygulandı.

![Küçültmede örtüşme](img/olcekleme.jpg)

### 6.3 Konvolüsyon ve bulanıklaştırma

Konvolüsyon, çekirdek çevrilmeden korelasyon biçiminde yazıldı:

```math
g(x, y) = \sum_{j=-r}^{r} \sum_{i=-r}^{r} k(i, j)\, f(x + i,\; y + j)
```

Görüntünün dışına taşan $f$ değerleri kenar moduna göre okunur. İç döngü düz bellekte çalışır: satırın kenarları genişletilmiş
bir kopyası alınır ve her ağırlık için bütün satır tek seferde çarpılıp toplanır. Bu düzen derleyicinin SIMD ile
vektörleştirmesine izin verir. Örneğin 5,5 MP bir görüntüde, tek iş parçacığıyla Gauss σ = 20 süresi 1324 ms'den 392 ms'ye indi.

- **Kutu bulanıklığı.** (2r+1)² pencerenin ortalamasıdır ve **kayan toplamla** hesaplanır: pencere bir piksel kayınca giren
  değer eklenir, çıkan değer çıkarılır.

  ```math
  S(x+1) = S(x) + f(x + r + 1) - f(x - r)
  ```

  Önce satırlar, sonra sütunlar işlenir. Piksel başına iş sabittir ve yarıçaptan bağımsızdır: r = 2'de 60 ms, r = 50'de 61 ms.
- **Gauss.** Ağırlıklar $w_i = e^{-i^2/2\sigma^2} / \sum_j e^{-j^2/2\sigma^2}$, yarıçap $\lceil 3\sigma \rceil$'dır.
  2B Gauss ayrılabilir, yani $G(x, y) = G(x)\thinspace G(y)$; bu yüzden önce yatay, sonra dikey 1B geçiş yapılır.
  σ = 1,5'te 11 × 11 = 121 çarpma yerine 2 × 11 = 22 çarpma yeter.
- **Medyan.** Penceredeki değerlerin ortancasıdır; tuz-biber gürültüsünü kenarları yaymadan siler. **Huang'ın kayan
  histogramı** kullanıldı: pencere sağa kayınca 256 kutulu histograma giren sütun eklenir, çıkan sütun çıkarılır. Ortanca
  her seferinde baştan aranmaz, bir önceki konumdan adım adım kaydırılır. Piksel başına maliyet O(r)'dir; her pencereyi
  sıralamak O(r² log r) olurdu. Test, `std::nth_element` ile yazılmış başvuru uygulamasıyla aynı sonucu bekler.

![Medyan ile tuz-biber gürültüsü temizleme](img/medyan.jpg)

- **Bilateral (kenar koruyan yumuşatma).** Bir komşunun ağırlığı hem uzaklığına hem de renk farkına bağlıdır:

  ```math
  g(\mathbf{p}) = \frac{\sum_{\mathbf{q}} w(\mathbf{p}, \mathbf{q})\, f(\mathbf{q})}{\sum_{\mathbf{q}} w(\mathbf{p}, \mathbf{q})},
  \qquad
  w(\mathbf{p}, \mathbf{q}) = e^{-\lVert \mathbf{p} - \mathbf{q} \rVert^2 / 2\sigma_s^2}\;
                              e^{-\lVert f(\mathbf{p}) - f(\mathbf{q}) \rVert^2 / 2\sigma_r^2}
  ```

  Kenarın öbür yakasındaki piksellerin rengi çok farklı olduğu için neredeyse hiç sayılmazlar. Pencere yarıçapı
  $\lceil 2\sigma_s \rceil$'dır. Üstel fonksiyon döngüde hiç çağrılmaz: uzaklık ağırlıkları her pencere konumu için, renk
  ağırlıkları her kanal farkı (0–255) için önceden tabloya alınır. Kanalların Gauss'larının çarpımı, Öklid uzaklığının
  Gauss'una eşittir: $\prod_c e^{-d_c^2/2\sigma^2} = e^{-\sum_c d_c^2/2\sigma^2}$. Bu yüzden üç tablo okuması formülün
  tam karşılığını verir.

### 6.4 Keskinleştirme

```math
K = \begin{bmatrix} 0 & -a & 0 \\ -a & 1+4a & -a \\ 0 & -a & 0 \end{bmatrix}
```

Ağırlıkların toplamı 1 olduğu için düz bölgeler değişmez; a = 0 görüntüyü hiç değiştirmez.

**Keskinlik maskesi (unsharp mask).** Görüntüden bulanık kopyası çıkarılır, kalan ayrıntı güçlendirilip geri eklenir. Eşik t,
düz bölgedeki gürültünün de büyütülmesini önler.

```math
d = f - G_\sigma * f, \qquad
g = \begin{cases} f + a\,d & \lvert d \rvert \ge t \\ f & \text{değilse} \end{cases}
```

![Keskinlik maskesi](img/keskinlestirme.jpg)

### 6.5 Kenar bulma

Renkli girdi önce griye çevrilir; çıktı tek kanallıdır.

- **Sobel ve Prewitt.** Yatay ve dikey türev, ayrılabilir çekirdeklerle hesaplanır. Prewitt'te $[1\ 2\ 1]$ yerine
  $[1\ 1\ 1]$ kullanılır. Büyüklük, en güçlü kenar 255 olacak biçimde ölçeklenir ya da doğrudan kırpılır.

  ```math
  G_x = \begin{bmatrix} 1 \\ 2 \\ 1 \end{bmatrix} \begin{bmatrix} -1 & 0 & 1 \end{bmatrix} * f, \qquad
  G_y = \begin{bmatrix} -1 \\ 0 \\ 1 \end{bmatrix} \begin{bmatrix} 1 & 2 & 1 \end{bmatrix} * f, \qquad
  \lvert \nabla f \rvert = \sqrt{G_x^2 + G_y^2}
  ```

- **Laplace.** İkinci türevin mutlak değeridir. 4 komşulu `[0 1 0; 1 −4 1; 0 1 0]` çekirdeği ya da köşegenlerle 8 komşulu
  çekirdek kullanılır.
- **Kabartma.** Sol üstten sağ alta yönlü türev alınır, güç katsayısıyla çarpılır ve 128 eklenir; böylece düz bölgeler orta
  gri olur.
- **Canny** dört adımda çalışır:
  1. Gauss (σ = 1,4) gürültüyü bastırır.
  2. Sobel ile gradyanın büyüklüğü ve yönü bulunur.
  3. *En büyük olmayanı bastırma:* yön dört sektörden birine (0°, 45°, 90°, 135°) yuvarlanır. Piksel bu yöndeki iki
     komşusundan güçlü değilse silinir, böylece kenarlar bir piksel kalınlığına iner.
  4. *Çift eşik ve histerezis:* büyüklüğü üst eşiği (100) aşan piksel kesin kenardır. Alt eşik (40) ile üst eşik arasındakiler
     ancak bir kesin kenara 8 komşulukla bağlıysa kalır. Bağlantı, kesin kenarlardan başlayan bir yığınla yayılarak bulunur.

  Sonuç kopuksuz, tek piksel kalınlığında çizgilerdir; manzara örneğinde 3176 kenar pikseli bulundu.

![Sobel ve Canny](img/kenarlar.jpg)

- **Hough doğru dönüşümü.** Her doğru normal biçimde yazılır:

  ```math
  \rho = x\cos\theta + y\sin\theta, \qquad \theta \in [0^\circ, 180^\circ), \quad
  \rho \in [-\lceil \sqrt{W^2 + H^2}\,\rceil,\ \lceil \sqrt{W^2 + H^2}\,\rceil]
  ```

  Canny'nin bulduğu her kenar pikseli, içinden geçebilecek bütün doğrulara oy verir: her θ adımı (1°) için bir ρ değeri.
  Birikim dizisinde çok oy toplayan (ρ, θ) hücreleri görüntüdeki doğrulardır. Oylama θ'ya göre bölünür: her iş parçacığı
  yalnızca kendi θ satırlarına yazdığı için kilit gerekmez. Ardından 3 × 3 yerel tepeler oy sırasıyla alınır. Seçilmiş bir
  doğruya çok yakın olan aday (|Δθ| < 4° ve |Δρ| köşegenin %2'sinden, en az 8 pikselden küçük) aynı çizginin kopyası sayılıp
  atlanır; θ ≈ 0° ile θ ≈ 180°
  aynı doğrultu olduğundan yakınlık bu sarmayla da denenir. Bir doğru için gereken en az oy, görüntünün kısa kenarının
  %30'udur.

![Hough ile yol kenarları ve ufuk](img/hough.jpg)

### 6.6 Histogram

Histogram $h(v)$, her bayt değerinden kaç piksel olduğunu sayar. Birikimli dağılım
$\mathrm{cdf}(v) = \sum_{u \le v} h(u)$ olarak tanımlanır.

- **Eşitleme.**

  ```math
  T(v) = \mathrm{round}\!\left(\frac{\mathrm{cdf}(v) - \mathrm{cdf}_{\min}}{N - \mathrm{cdf}_{\min}} \cdot 255\right)
  ```

  Renkli görüntüde varsayılan yöntem parlaklığa göre eşitlemedir: $Y$ eşitlenir ve pikselin üç kanalına aynı fark
  $T(Y) - Y$ eklenir, böylece renk tonu korunur. "Her kanal ayrı" seçeneği renkleri kaydırabilir.
- **Otomatik kontrast.** Önce iki uçtan pikselin %c'si (aykırı değerler) atılır. Kalan en koyu ton $L$ ve en açık ton $H$,
  doğrusal olarak $p' = 255\thinspace (p - L)/(H - L)$ ile gerilir. Bütün kanallara aynı tablo uygulandığı için renk dengesi bozulmaz.
  Sisli göl örneğinde tonlar 121–206 aralığından 0–255'e gerildi.

![Otomatik kontrast](img/otokontrast.jpg)

![Histogram eşitleme](img/histogram.jpg)
*Karanlık fotoğrafta (tonlar 1–52) eşitleme ayrıntıyı ortaya çıkarır ama gürültüyü de büyütür. Ardından uygulanan bilateral
süzgeç düz bölgeleri temizler, kenarları korur (zincir: eşitleme → bilateral).*

### 6.7 Bölütleme

- **Otsu eşikleme.** Eşik t pikselleri iki sınıfa ayırır; sınıfların ağırlıkları $\omega_0, \omega_1$, ortalamaları
  $\mu_0, \mu_1$'dir. Sınıflar arası varyansı en büyük yapan eşik seçilir:

  ```math
  t^{*} = \arg\max_{t}\; \omega_0(t)\,\omega_1(t)\,\big[\mu_0(t) - \mu_1(t)\big]^2
  ```

  Bütün eşikler histogram üzerinde birikimli toplamlarla tek geçişte denenir. Aynı varyansı veren bir eşik aralığı varsa
  (iki küme arasındaki boş tonlar) ortadaki seçilir. Tek tonlu görüntüde eşik 128'dir.
- **Uyarlamalı eşik.** Her piksel kendi penceresinin ortalamasıyla karşılaştırılır: $Y < m_r(x, y) - c$ ise $p' = 0$,
  değilse $255$. Ortalama, kutu bulanıklığıyla (kayan toplam, piksel başına O(1)) hesaplanır. Gölgeli bir sayfada tek eşik
  sayfanın bir kısmını karartır; yerel ortalama ise ışıktaki değişimi izler.

![Belge: Otsu ve uyarlamalı eşik](img/belge.jpg)

- **Morfoloji.** Yapı elemanı B üzerinde en küçük (aşındırma) ya da en büyük (genişletme) değer alınır:

  ```math
  (f \ominus B)(\mathbf{x}) = \min_{\mathbf{b} \in B} f(\mathbf{x} + \mathbf{b}), \qquad
  (f \oplus B)(\mathbf{x}) = \max_{\mathbf{b} \in B} f(\mathbf{x} + \mathbf{b})
  ```

  *Açma* önce aşındırır sonra genişletir; küçük parlak lekeleri ve ince köprüleri siler. *Kapama* önce genişletir sonra
  aşındırır; küçük koyu delikleri doldurur. Kare eleman ayrılabilir, önce satırlar sonra sütunlar işlenir. Disk elemanı
  ($dx^2 + dy^2 \le r^2 + r$) için aynı satır işlemi her satırda o satırın yarı genişliğiyle uygulanır. İşlem bütün satır
  üzerinde tek seferde yapıldığı için vektörleşir. Test, kaba kuvvet başvuru uygulamasıyla aynı sonucu bekler
  (`Morphology.MatchesBruteForceReference`).
- **Bağlı bileşen etiketleme.** İki geçişli birleşim-bul (union-find) kullanılır:
  1. İlk geçişte her ön plan pikseli sol ve üst komşularının (8 komşulukta köşegenlerin de) etiketini alır. İki farklı etiket
     karşılaşırsa birleştirilir; küçük numara kök olur.
  2. İkinci geçişte her etiket köküne çevrilir. Alanı en küçük alan sınırından küçük olan bileşenler zemine katılır.

  Her bileşen için alan, onu kapsayan dikdörtgen ve ağırlık merkezi hesaplanır. Bileşen renkleri ton çemberinde altın oranla
  ilerler, böylece komşu numaraların renkleri belirgin biçimde farklı olur. Test, rastgele görüntülerde taşma dolgusuyla
  (flood fill) aynı sonucu bekler.

![Hücre sayma: açma ve aşındırma](img/hucreler.jpg)
*Girdide 26 hücre var. Açma (r = 1) 23 nesne sayar, çünkü köprüyle bağlı ve iç içe geçmiş hücreler tek nesne olarak kalır.
Aşındırma (r = 6) dokunan hücreleri ayırır ve 26 sayar. Açma ince köprüyü siler ama kalın temas noktasını silemez; ayırmak
için daha güçlü aşındırma gerekir, o da hücreleri küçültür.*

### 6.8 Efektler

- **Gürültü.** İki tür var: tuz-biber (piksellerin %p'si rastgele siyah ya da beyaz olur) ve Gauss (her kanala
  $\mathcal{N}(0, \sigma^2)$ eklenir). Rastgele sayılar SplitMix64 üretecinden gelir; normal dağılım Box–Muller dönüşümüyle
  elde edilir: $z = \sqrt{-2\ln u_1}\thinspace \cos(2\pi u_2)$. Her satırın üreteci tohumdan ve satır numarasından türetilir. Bu yüzden
  aynı tohum hep aynı gürültüyü verir ve sonuç iş parçacığı sayısından bağımsızdır.
- **Floyd–Steinberg.** Her kanal $L$ tona yuvarlanır ve yuvarlama hatası henüz işlenmemiş komşulara şu oranlarla dağıtılır
  ($\ast$ işlenen pikseldir):

  ```math
  \begin{bmatrix} & \ast & \tfrac{7}{16} \\ \tfrac{3}{16} & \tfrac{5}{16} & \tfrac{1}{16} \end{bmatrix}
  ```

  Satırlar yılan gibi, bir sağa bir sola taranır; böylece yönlü desen oluşmaz. Her piksel öncekinin hatasını beklediği için
  bu algoritma sıralı çalışır (§8).
- **Piksel mozaik.** Görüntü b × b karelere bölünür ve her kare kendi ortalama rengine boyanır.
- **Vinyet.** Merkezden normalize uzaklık elips biçimindedir ve köşede 1 olur: $d = \sqrt{(n_x^2 + n_y^2)/2}$. Buradan
  $t = \mathrm{clamp}((d - d_0)/(1 - d_0), 0, 1)$ bulunur ve piksel $1 - k\thinspace t^2(3 - 2t)$ ile çarpılır. Bu yumuşak basamak
  eğrisi sayesinde karartma birden başlamaz.
- **Özel 3×3 çekirdek.** $g = \sum w_{ij}\thinspace p_{ij} / \text{bölen} + \text{ofset}$. Bölen 0 verilirse ağırlıkların toplamı
  kullanılır (o da 0 ise 1). Türev çekirdekleri için isteğe bağlı mutlak değer ve kenar modu seçilebilir. Arayüzde dokuz
  ağırlık 3 × 3 kutu ızgarası olarak gösterilir.

![Efektler](img/efektler.jpg)

## 7. Hazır zincirler

Hazır zincirler birkaç işlemi tek tıklık bir filtrede birleştirir. Kütüphanenin içinde aynı `ops` işlevleriyle kurulurlar.

**Belge tarama** (`document_scan`) şu sırayla çalışır: gri → Gauss (σ = 1) → uyarlamalı eşik (pencere 51 × 51, ofset 12) ya da
Otsu. Varsayılan uyarlamalı yöntem, tek eşiğin kararttığı gölgeli köşeyi de temiz okur (§6.7'deki görsel).

![Arayüzde belge tarama](img/arayuz_belge_tarama.png)

**Nesne sayma** (`count_objects`) beş adımdan oluşur:

1. Gri → Gauss (σ = 2): ahşap dokusu ve gürültü bastırılır.
2. Otsu eşiği → ikili maske. Nesnelerin zeminden açık mı koyu mu olduğu kendiliğinden seçilir: piksellerin az olan sınıfı
   nesne sayılır, çünkü zemin genellikle görüntünün çoğunu kaplar.
3. Disk elemanla açma (r = 2): küçük lekeler ve nesneleri birbirine bağlayan ince köprüler silinir.
4. 8 komşulu bağlı bileşen etiketleme; 30 pikselden küçük bileşenler atılır.
5. Nesneler görüntünün üzerine yarı saydam renkle boyanır, her birinin kapsayan dikdörtgeni ve numarası çizilir.

Sonuç mesajı şöyledir: "11 nesne bulundu · Otsu eşiği 117 · açık nesneler".

![Nesne sayma](img/nesne_sayma.jpg)

## 8. Çok çekirdek

`parallelFor(begin, end, fn, grain)` satırları eşit parçalara böler. Her parça yalnızca kendi satırlarını yazar; bu yüzden
kilit gerekmez ve sonuç iş parçacığı sayısından bağımsızdır, bayt bayt aynıdır. Test 27 işlem ve kipi 1, 2, 3, 7 ve otomatik
iş parçacığı sayısıyla karşılaştırır (`Parallel.ResultsDoNotDependOnThreadCount`).

```cpp
parallelFor(0, h, [&](int y0, int y1) {
    for (int y = y0; y < y1; ++y) { /* yalnızca dst.row(y) yazılır */ }
}, rowGrain(w, ch, 1.0));   // parça en az ~32 bin iş birimi: küçük görüntüde iş parçacığı açılmaz
```

- **Kalıcı iş parçacığı havuzu.** İlk sürüm her çağrıda 15 `std::jthread` açıp kapatıyordu ve bu çağrı başına yaklaşık 0,6 ms
  tutuyordu. Sobel 9 geçiş yaptığı için bu maliyeti 9 kez ödüyordu; 16 iş parçacığında hızlanması yalnızca 1,2× idi. Havuzda
  işçiler `std::condition_variable` üzerinde bekler. İş gelince her biri bir `std::atomic` sayaçtan sıradaki parçayı alır:
  boşalan işçi bir sonrakini aldığı için yük kendiliğinden dengelenir. Çağıran iş parçacığı da çalışmaya katılır. Böylece
  çağrı başına maliyet yaklaşık 1 µs'ye indi ve Sobel'in süresi 6,7 ms oldu (2,6×).
- **Eşzamanlı ve iç içe çağrılar.** Havuz meşgulse (örneğin arayüzde önizleme hesaplanırken aynı anda uygulama yapılıyorsa)
  çağıran beklemez, geçici iş parçacıkları açar. Paralel bir işlemin içinden yapılan başka bir paralel çağrı, `thread_local`
  bir bayrak sayesinde sırayla çalışır; böylece kilitlenme olmaz.
- **Bellek.** Büyük bloklar §3'teki `PixelAllocator` ile yeniden kullanılır.

Ölçüm `imglib-cli --bench --repeat 5` ile yapıldı: 1920 × 1080 RGB yapay görüntü, her filtre varsayılan ayarlarıyla, 5
denemenin en iyisi. Makine Intel Core i5-13450HX (10 çekirdek, 16 mantıksal), derleyici GCC 16 `-O3`.

| Filtre | 1 iş parçacığı | 16 iş parçacığı | Hızlanma | Neden |
|---|---:|---:|---:|---|
| `median` | 249 ms | 22 ms | 11,4× | Piksel başına ağır iş, satırlar bağımsız |
| `bilateral` | 1399 ms | 164 ms | 8,5× | |
| `rotate_free` · `pixelate` | 47 · 12 ms | 5,8 · 1,4 ms | 8,0× · 8,4× | |
| `hsv` · `sepia` · `vignette` | 52 · 12 · 21 ms | 8,0 · 2,0 · 3,5 ms | 6,6× · 6,0× · 5,9× | Piksel başına kayan nokta hesabı |
| `invert` · `gamma` · `equalize` | 2,6 · 2,7 · 8,7 ms | 0,7 · 0,6 · 1,9 ms | 4,0× · 4,2× · 4,7× | Tablo okuma, bellek hızıyla sınırlı |
| `gaussian` · `sharpen` · `sobel` · `canny` | 24 · 25 · 18 · 30 ms | 6,1 · 8,1 · 6,7 · 10,5 ms | 3,9× · 3,1× · 2,6× · 2,9× | Float ara görüntüler, birkaç geçiş |
| `document_scan` · `count_objects` | 18 · 34 ms | 7,0 · 19 ms | 2,6× · 1,8× | Zincirin bir kısmı sıralı |
| `components` · `dither` | 21 · 37 ms | 16 · 35 ms | 1,3× · 1,1× | Algoritma gereği sıralı |
| **39 filtrenin toplamı** | **2244 ms** | **394 ms** | **5,7×** | |

İyileşme adım adım şöyle oldu (39 filtrenin toplamı, 16 iş parçacığı):

| Sürüm | Toplam | Hızlanma |
|---|---:|---:|
| İlk paralel sürüm (her çağrıda yeni iş parçacıkları) | 706 ms | 3,0× |
| + piksel belleği önbelleği; seri kalan dönüşümler (gri, bayt ↔ float, gradyan büyüklüğü) paralel | 542 ms | 4,3× |
| + kalıcı iş parçacığı havuzu | 433 ms | 4,9× |
| + histogram, eşitleme, sepya, çevirme ve 90° döndürme de paralel | 394 ms | 5,7× |

**Neden hepsi 16 kat hızlanmıyor (Amdahl yasası).** Bazı algoritmalar doğası gereği sıralıdır. Floyd–Steinberg her pikselin
hatasını sağ ve alt komşulara taşır, yani her piksel bir öncekini bekler. Bağlı bileşenlerdeki birleşim-bul geçişi ve
Canny'deki histerezis de sıralıdır. Tablo okuyan hafif filtreler (negatif, gamma) ise bellek hızıyla sınırlıdır ve 4 kat
civarında doyar. En ağır filtrede bile tavan 16× değildir: 16 mantıksal iş parçacığı 16 tam çekirdek demek değildir. Bu
işlemcide 6 performans çekirdeği ikişer iş parçacığı çalıştırır, kalan 4 çekirdek daha yavaş verimlilik çekirdekleridir.

## 9. Arayüz

| | |
|---|---|
| ![Karşılama ekranı](img/arayuz_karsilama.png) | ![Geçmiş](img/arayuz_gecmis.png) |
| Karşılama ekranı: bırakma alanı, örnek görüntü, kısayollar. | Gauss → gri → Canny uygulandı (3 adım), üstüne negatif önizleniyor. *Tek* kipinde düğme basılı tutulunca girdi görünür. |

![Yan yana karşılaştırmada nesne sayma](img/arayuz_nesne_sayma.png)
*Yan yana kipte nesne sayma. Uzun sonuç başlığı sütuna sığmayınca "…" ile kısaltılır, tamamı ipucunda görünür.*

| Bileşen | Görev |
|---|---|
| `MainWindow` | Menüler, filtre ağacı ve arama, tuval, denetçi kartları, durum çubuğu; komut satırı seçenekleri |
| `ParamPanel` | `ParamSpec` listesinden ayar formunu üretir: kaydırıcı + sayı kutusu, anahtar, açılır liste, 3 × 3 ızgara |
| `ImageView` | Yakınlaştırma (%5–%3200, imlecin altındaki nokta yerinde kalır), kaydırma, bölünmüş görünüm; bütün görünümler eşzamanlı |
| `HistogramView` | Parlaklık ya da RGB histogramı, girdi çizgisi, log ölçeği, tepe kırpma |
| `History` | Geri al / ileri al (Memento): orijinal görüntü ve her adımın tarifiyle sonucu, bellek sınırıyla |
| `Previewer` | Arka planda önizleme (`QtConcurrent::run` + `QFutureWatcher`) |
| `EmptyState` | Karşılama ekranı: bırakma alanı, son açılan 5 dosya, kısayollar |
| `Theme`, `Widgets`, `Delegates` | Koyu tema, kodla çizilen simgeler; özel kaydırıcı, anahtar ve tuval başlığı; liste çizimi |
| `QtBridge` | `imglib::Image` ↔ `QImage` dönüşümü (tek temas noktası, derin kopya) |

Tasarım kararları:

- **Pencere donmaz.** Önizleme arka plandaki bir iş parçacığında hesaplanır. Ayar değiştikçe yeni istek gelir, ama yalnızca en
  son istek hesaplanır, aradakiler atlanır. Canlı önizleme 40 ms içindeki değişiklikleri tek isteğe birleştirir. 200 ms'den
  uzun süren hesaplarda "Hesaplanıyor…" etiketi ve kayan bir çubuk görünür. Bir hata olursa uygulama çökmez, hata sonuç
  olarak gösterilir.
- **Geçmiş.** Her adım tarifiyle birlikte saklanır. Ara sonuçlar bellek sınırını (512 MiB) aşınca eskileri atılır; o adıma
  dönülünce sonuç tariften yeniden hesaplanır. Orijinal görüntü ve o anki görüntü hiç atılmaz. Geri alınan adımlar yeni bir
  adım uygulanana kadar silinmez ve eğik yazıyla gösterilir.
- **Renk algısı.** Zeminler tonsuz koyu gridir, böylece görüntünün renkleri çevreden etkilenmeden değerlendirilir. Tek vurgu
  rengi yalnızca seçimi ve birincil eylemi gösterir. Yazıların panel zeminine karşıtlığı ana yazıda 15:1, ikincil yazıda 7:1,
  en soluk okunur yazıda 5,5:1'dir; hepsi WCAG AA sınırı olan 4,5:1'in üstündedir.
- **Kullanım ayrıntıları.**
  - Her menü öğesinin kendine ait bir Alt harfi var (test ediliyor).
  - Klavye odak halkası yalnızca klavyeyle gelindiğinde görünür.
  - Panel kaydırılırken, odakta olmayan bir kaydırıcının değeri tekerlekle değişmez.
  - Geri alınan adım yalnız renkle değil, eğik yazıyla da ayrılır.
  - Seçimler (karşılaştırma kipi, açık kategoriler, son klasör) `%APPDATA%\ImageLab\ImageLab.ini` dosyasında saklanır.
- **Otomatik sürülebilirlik.** Arayüz `--sample --apply --filter --recipe --save --screenshot --compare --settings-dir`
  seçenekleriyle ekranda gösterilmeden açılıp bir senaryoyu oynatabilir. Bu rapordaki ekran görüntüleri böyle alındı ve
  dağıtım scriptinin duman testi de aynı yolu kullanır.

Arayüz tasarımı Faz 5'te Claude Design'da üç pano olarak hazırlandı (ana pencere, boş durum, renkler ve bileşenler), sonra
Qt'ye aktarıldı.

## 10. Komut satırı aracı

```powershell
imglib-cli foto.jpg -f grayscale -f "gaussian sigma=1.5" -f canny -o kenarlar.png   # zincir; her adımın süresi yazılır
imglib-cli foto.jpg --recipe tarif.txt -o sonuc.png                                 # arayüzden kaydedilen tarif
imglib-cli samples\paralar.jpg -f count_objects -o sayim.png                         # 11 nesne bulundu · Otsu eşiği 117
imglib-cli --list                                                                    # 39 filtre, parametreleri ve aralıkları
imglib-cli --bench --repeat 5                                                        # tek / çok iş parçacığı tablosu
```

Seçenekli parametreler sıra numarasıyla verilir (`interp=0`); her seçeneğin numarasını `--list` gösterir. Bütün seçenekler
[README](../README.md) dosyasında anlatılıyor.

## 11. Testler

Testlerin hepsi `ctest --preset release` komutuyla çalışır; Release ve Debug derlemelerinde 173/173 geçiyor.

| Grup | Sayı | Ne sınanıyor |
|---|---:|---|
| Kütüphane (GoogleTest) | 160 test, 47 grup | Görüntü tipi, bellek, dosya biçimleri, her işlem, filtre API'si, tarifler, iş parçacıkları |
| Komut satırı | 12 | Çıkış kodları, `--list`, `--bench`, para ve şekil sayma, belge tarama, Türkçe dosya adı, gri PGM |
| Arayüz (Qt Test, ekransız) | 33 | Pencere kullanıcı gibi sürülür: tıklama, sürükleme, kısayol, sürükle-bırak |

Kullanılan yaklaşımlar:

- **Özellik testleri.** Beklenen çıktı elle hesaplanmaz, değişmemesi gereken bir özellik sınanır: negatifin negatifi girdinin
  kendisidir (`Point.InvertTwiceIsIdentity`); 4 × 90° döndürme girdiyi verir; düz görüntüde Sobel sıfır, kabartma orta gri
  çıkar; HSV gidiş-dönüşü kayıpsızdır; histogramın toplamı piksel sayısına eşittir.
- **Başvuru uygulamaları.** Hızlı algoritma, yavaş ama doğruluğu apaçık bir uygulamayla karşılaştırılır: medyan
  `std::nth_element` ile, morfoloji kaba kuvvetle, bağlı bileşenler rastgele görüntülerde taşma dolgusuyla, kutu bulanıklığı
  doğrudan ortalamayla, zincir de elle yapılan adımlarla (`Pipeline.RunMatchesManualChain`).
- **İş parçacığı bağımsızlığı.** 27 işlem ve kip, farklı iş parçacığı sayılarında bayt bayt aynı çıkmalıdır. Havuz ayrıca
  arka arkaya 2000 çağrıyla ve 4 iş parçacığından aynı anda gelen çağrılarla sınanır.
- **Dosya biçimleri.** PNM, BMP ve PNG için kaydedip geri okuma; BMP satır dolgusu (tek genişlik), gri BMP paleti, bozuk
  başlıkta hata, UTF-8 yol. Her biçimde küçük bir dosyanın başlığı dev bir boyut yazabilir; bu dosya reddedilmeli ama
  tek renkli, çok sıkışmış geçerli dosyalar açılmalı.
- **Hata yönetimi.** Aralık dışı parametre, bilinmeyen anahtar, olmayan dosya ve dev boyut, anlaşılır bir mesajla
  `std::invalid_argument` ya da `IOError` vermelidir.
- **Arayüz testleri** şunları sınar:
  - Görünen sonuç, kütüphanenin doğrudan ürettiğiyle aynı mı?
  - Önizleme arka planda mı hesaplanıyor?
  - Geri al ve ileri al doğru çalışıyor mu?
  - Kaydedilen tarif, kaydedilen görüntüyle aynı sonucu veriyor mu?
  - Uygula'dan sonra (ya da Geri al → İleri al'dan, tarif uygulamaktan sonra) Kaydet filtreyi iki kez uyguluyor mu?
  - Uzun başlık kısalıyor mu?
  - 20 örnek görüntünün her biri açılıyor mu?

### Simülasyon taramaları

Birim testleri tek tek durumları sınar. Taramalar ise gerçek `imglib-cli.exe` ve `ImageLab.exe` dosyalarını binlerce kez
çalıştırır. Arayüz ekransız açılır (`QT_QPA_PLATFORM=offscreen`), ekranda pencere görünmez. Betikler `tests/sim/` içinde
(Python 3 + Pillow). Bir çalıştırma şu durumlarda sorun sayılır:

- çökme: çıkış kodu 0, 1 ya da 2 dışında bir şey;
- 90 saniyeyi aşan takılma;
- 1 MB'tan küçük bir dosya için 400 MB'tan fazla bellek;
- yanlış sonuç.

| Tarama | Çalıştırma | Ne yapılıyor |
|---|---:|---|
| Filtre uç değerleri (`cli_params.py`) | 1860 | Her filtre varsayılan ayarla 20 örnekte; her parametre en küçük ve en büyük değerinde 1×1, 1×64, 64×1, 2×3 gri, 17×13 RGBA ve 97×61 görüntülerde; ayrıca tek ve çok iş parçacığında sonuç baytları karşılaştırılır |
| Bozuk dosyalar (`corrupt_files.py`) | 8771 + 3821 | 22 sağlam tohum dosyadan (PNM'nin 4 türü, 8 tür BMP, 5 tür PNG, 5 tür JPEG) kesmeler, rastgele bayt bozmaları, başlık alanlarına uç değerler ve iki kenarı birden büyük başlıklar türetilir. Dosyalar önce komut satırında, sonra bir kısmı arayüzde açılır. Tohumların hepsi açılmalı |
| Arayüz (`gui_sweep.py`) | 339 | Her örnek × 3 karşılaştırma kipi; her filtrede arayüzün kaydettiği sonuç = komut satırının sonucu (piksel piksel); tarif kaydet → komut satırında ve arayüzde uygula; 5 kayıt biçimi; 1×1'den 16384×2'ye tuhaf boyutlar; 14 hatalı girdi (doğru mesajla reddedilmeli) |

Taramalara ek olarak uygulama bir kez de elle, gerçek bir kullanıcı gibi tıklanarak denendi. §12'deki son yedi hatadan altısını
bu deneme ve taramalar buldu. Yedincisi (sahipsiz kalan önizleme hesabı) o sırada arayüz kodu okunurken bulundu.
Düzeltmelerden sonra taramaların hiçbirinde sorun kalmadı:

- çökme, takılma ya da aşırı bellek yok;
- sağlam dosyaların hepsi açılıyor;
- arayüz ile komut satırı bütün filtrelerde aynı sonucu veriyor.

## 12. Bulunan hatalar ve dersler

Geliştirme sırasında bulunup düzeltilen gerçek hatalar. Çoğu önce başarısız bir testle gösterildi, sonra düzeltildi.

| Sorun | Neden | Çözüm | Güvence |
|---|---|---|---|
| Uygula'dan sonra Kaydet, filtreyi bir kez daha uygulayıp kaydediyordu | Canlı önizleme yeni girdide (uygulanmış sonuçta) aynı filtreyi yeniden hesaplıyordu | Uygula'dan sonra önizleme bekletilir; ayar değişikliği, filtre seçimi, F5 ya da başka bir adıma gitmek beklemeyi bitirir | `applyThenSaveDoesNotApplyTwice` |
| Nesne sayma ile bağlı bileşenlerde "Çıktı" seçeneklerinin sırası tersti | İki filtre ayrı ayrı yazılmıştı | Sıra aynı yapıldı: 0 = renkli etiketler, 1 = görüntü üzerinde | `Presets.OutputChoiceMeansTheSameInBothFilters` |
| `--list` aralıkları bilimsel gösterimle yazıyordu (1e+05) | En kısa gösterimi seçen `std::to_chars` | Tam sayılar sabit gösterimle yazılır (100000) | `formatNumber` testleri |
| `--bench` tablosu uzun adlarda kayıyordu | Türkçe harfler UTF-8'de 2 bayt tutar; bayt sayısı görünen genişliğe eşit değil | Görünen uzunluk hesaplanır, uzun adlar "…" ile kısaltılır | Elle denendi |
| Hafif filtreler çok çekirdekte hızlanmıyordu (1,0–1,5×) | Her çağrıda iş parçacığı açmak ~0,6 ms tutuyordu; yeni büyük bellekte sayfa hataları oluşuyordu | Kalıcı havuz ve blok önbelleği (§8) | `--bench`, havuz testleri |
| Filtre seçilince açılan kategori sonraki açılışta kapalı geliyordu | Açık kategoriler yalnızca tıklamada kaydediliyordu | Durum, ağacın açıldı/kapandı sinyallerinden kaydedilir | `filterTreeCategories` |
| Menülerde aynı Alt harfi iki öğede kullanılıyordu (Dosya'da K; Görünüm'de Y, T, B) | Alt + harf öğeler arasında gezer, hiçbirini çalıştırmaz | Harfler ayrıldı | `menuMnemonicsAreUnique` |
| Eşitleme seçeneğinde "renkler korunur" yazıyordu | Parlaklığa göre eşitleme tonu korur ama karanlık görüntüde doygunluğu düşürür | Metin "renk tonu korunur" oldu | — |
| Yan yana kipte uzun sonuç başlığı sağdan kesiliyordu | `QLabel` zengin metni kısaltmaz, sığmayan kısmı keser | `CaptionLabel`: "…" ile kısaltır, tam metni ipucunda gösterir | `longCanvasTitleIsElided` |
| Durum çubuğu açılan dosyanın tam yolunu yazıyordu, ekran görüntülerinde kullanıcı klasörü görünüyordu | — | Yalnızca dosya adı yazılır; tam yol başlıktaki adın ipucunda | — |
| Proje klasörünün adında Türkçe ı vardı (`ımage_lab`) | ASCII dışı yollar bazı derleme ve dağıtım araçlarında sorun çıkarabilir | Klasörün adı `ImageLab` oldu | — |
| `windeployqt` "Process failed to start" hatası veriyordu | `--translations` seçeneği qt6-tools paketindeki `lconvert`'i istiyor | `--no-translations`; Qt'nin Türkçe çevirisi doğrudan kopyalanır | Duman testi |
| Dağıtım scriptinde Türkçe metinler bozuluyordu | Windows PowerShell 5.1, BOM'suz dosyayı sistem kod sayfasıyla okur | Script UTF-8 BOM ile kaydedildi | — |
| Arayüz taraması kurulumsuz pakette çalıştırılınca ekrana art arda Qt hata pencereleri açılıyordu ("no Qt platform plugin could be initialized") | Pakette ekransız kip eklentisi (`platforms\qoffscreen.dll`) yok. Konsolu olmayan bir Qt programı eklentisini bulamayınca hata penceresi açar | Arayüz taramaları önce eklentiye bakar, yoksa hiçbir şey çalıştırmadan durur. Taramalar ve dağıtım scripti Windows'un hata pencerelerini kapatır; dağıtım scripti DLL'leri çalıştırmadan denetler (§14) | Betiklerin ön denetimi |
| Zip'teki yollar `\` ile yazılıyordu (`ImageLab\platforms\qwindows.dll`) | Windows PowerShell 5.1'in .NET Framework'ünde `ZipFile.CreateFromDirectory` ayırıcı olarak `\` yazar; ZIP standardı `/` ister. Bazı açıcılar böyle bir zip'i klasörsüz açar, Qt pencere eklentisini bulamaz | Girdi adları elle, `/` ile yazılır; script zip'i yeniden açıp düzenini denetler | `deploy.ps1` zip denetimi |
| Uygula → Geri al → İleri al'dan (ya da tarif uygulamaktan) sonra Kaydet, filtreyi yine iki kez uyguluyordu | Bekletme yalnızca Uygula'da kuruluyordu; varılan hâlin son adımı paneldeki filtre olsa da önizleme yeniden hesaplanıyordu | Son adım paneldeki filtre ve ayarların aynısıysa önizleme Uygula'daki gibi bekletilir | `redoAndRecipeDoNotApplyTwice` |
| Arka planda sahipsiz kalan bir önizleme hesabı, bekletilen önizlemeyi başlatabiliyordu | Geri al ile başlayan hesap, İleri al'dan sonra da "sürüyor" sayılıyordu | Yalnızca bu girdi ve bu filtre için süren hesap beklenir | `orphanedBackgroundPreviewIsNotSaved` |
| Renkli sonuç `.pgm` adıyla kaydedilince renkli PPM (P6), gri sonuç `.ppm` adıyla gri PGM (P5) yazılıyordu | PNM türü uzantıya değil kanal sayısına göre seçiliyordu | Türü uzantı belirler; renkli → gri dönüşümü BT.601 ile (§4) | `PNM.ExtensionDecidesGrayOrColor` |
| 49 baytlık bozuk bir PPM, 13621×12320'lik bir görüntüye "çözülüyordu" (1,4 GB, 13 s) | stb'de TGA açıktı. TGA'nın imzası yok, bozuk dosya TGA sanıldı, eksik veri sıfırla dolduruldu | stb'de yalnızca PNG, JPEG ve BMP derlenir | `Decode.OnlyPngJpegAndBmpReachStb` |
| 19 baytlık bir PNM başlığı (`P6 13000 13000 255`) 486 MB bellek ayırtıyordu | Görüntü, veri okunmadan önce kuruluyordu | Önce veri sayılır, sonra bellek ayrılır | `PNM.HugeHeaderWithoutDataFailsBeforeAllocating` |
| Sınırı aşan boyutlu bir PNG için stb önce yüzlerce MB ayırıyordu (872 MB) | Boyut, ancak stb'nin çözdüğü görüntüde denetleniyordu | Başlık `stbi_info` ile önceden okunur ve sınırlarla karşılaştırılır | `Decode.OversizedHeaderIsRejectedBeforeDecoding` |
| 42–766 baytlık JPEG ve BMP'ler 13000×13000'lik görüntülere "çözülüyordu" (1,4 GB'a varan bellek, 10 s); IDAT uzunluğu bozuk 180 baytlık bir PNG 931 MB ayırtıyordu | Boyut sınırlara sığıyordu; stb belleği veriye bakmadan ayırır, eksik veriyi doldurur | Çözmeden önce veri boyuta yetiyor mu diye bakılır (§4) | `Decode.TinyFileCannotClaimHugeImage`, `Decode.HighlyCompressedFilesStillOpen` |

Dersler:

- **Önce ölçmek.** Çok çekirdekte hızlanmayı iş parçacığı sayısı belirlemiyor; iş parçacığı açma ve sayfa hataları gibi sabit
  maliyetler ve seri kalan kısımlar belirliyor. `--bench` olmadan bu maliyetler görünmezdi.
- **Örnek görüntüyü de tasarlamak gerekir.** İlk hücre görüntüsünde açma, dokunan hücreleri ayıramadığı için sayı tutmadı;
  doğru araç güçlü aşındırma olmalıydı. Örnek görüntü artık bu farkı bilerek gösteriyor (§6.7).
- **Küçültmeden önce süzgeç.** Bilineer küçültme ince desende sahte halkalar üretir; önce Gauss uygulanmalı (§6.2).
- **Önce test.** Uygula → Kaydet hatası önce başarısız bir arayüz testiyle gösterildi; düzeltme o test geçince bitti sayıldı.
- **Simülasyon, birim testinin görmediğini bulur.** Birim testleri, yazanın aklına gelen durumları sınar. Binlerce bozuk dosya
  ve bir kullanıcı gibi yapılan tıklamalar, birim testlerinin kaçırdığı altı hatayı buldu. Her hata önce bir teste dönüştürüldü,
  sonra düzeltildi. Düzeltme geçici olarak geri alınınca testin düştüğü de denendi.

## 13. Bilinen sınırlar

- **Kanal başına 8 bit.** 16 bit PNG okunurken 8 bite indirilir; HDR desteklenmez.
- **Dosyadan alfa gelmez.** Saydam alanlar beyaz zemine oturtulur ve kaydedilen dosya saydam olmaz.
- **EXIF yönü okunmaz.** Telefonla dikey çekilmiş bir JPEG yan görünebilir; *90° döndür* ile düzeltilir.
- **Komut satırında seçenekler numarayla.** Seçenekli parametreler yalnızca sıra numarasıyla verilir (`interp=0`), adla
  verilemez.
- **Sıralı algoritmalar.** Floyd–Steinberg ve bağlı bileşen etiketleme sıralı çalışır (§8).
- **Kalın temaslı nesneler.** Nesne sayma, açmanın ayıramadığı kalın temaslı nesneleri tek sayar; bunları ayırmak için mesafe
  dönüşümü + havza (watershed) gibi bir yöntem gerekir, o yöntem yok.
- **Yalnız Windows'ta denendi.** Kod taşınabilir C++20 ve Qt 6 ile yazıldı, ama yalnızca Windows'ta (MSYS2) derlenip denendi.
  Dağıtım scripti de Windows'a özel.
- **İmzasız exe.** İnternetten indirilen pakette Windows SmartScreen uyarı verebilir; **Ek bilgi → Yine de çalıştır** ile
  açılır (README).
- **Boyut sınırı.** Kenar başına en çok 32 768 piksel, toplamda yaklaşık 180 MP. Bu boyutta bir görüntü 1–2 GB bellek ister.
  Veri denetimi (§4) bir alt sınırdır: yaklaşık 165 KB'lık bozuk bir JPEG yine 13000×13000'lik, çoğu gri bir görüntüye
  açılabilir.

## 14. Derleme ve dağıtım

Gerekenler: MSYS2 UCRT64 üzerinde GCC, CMake, Ninja ve `qt6-base` (kurulum adımları [README](../README.md) dosyasında).

```powershell
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Kurulumsuz paket için:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\deploy.ps1
```

Script şu adımları izler:

1. Release derlemesini yapar ve testleri çalıştırır.
2. `ImageLab.exe` ile `imglib-cli.exe`'yi `dist\ImageLab\` klasörüne kopyalar.
3. `windeployqt6` ile Qt DLL'lerini ve eklentilerini (platforms, styles, imageformats) ekler; Qt'nin Türkçe çevirisini
   (`qtbase_tr.qm`) ayrıca kopyalar.
4. Her exe ve DLL'in içe aktardığı DLL'leri `objdump` ile özyinelemeli tarar, eksik kalan MSYS2 DLL'lerini kopyalar. Qt'nin
   bağımlılıklarını (ICU, HarfBuzz, FreeType, libpng, zlib …) windeployqt zaten getirir; bu adımda eklenenler derleyicinin
   çalışma kitaplıklarıdır (libstdc++, libgcc, winpthread). Windows'un kendi DLL'leri (KERNEL32, USER32, `api-ms-win-crt-*`)
   her bilgisayarda bulunduğu için kopyalanmaz. Sonra paketi çalıştırmadan denetler: içe aktarılan her DLL pakette ya da
   Windows'ta, pencere eklentisi (`platforms\qwindows.dll`) pakette olmalı. Biri eksikse script durur. Eksik DLL'de Windows,
   eksik eklentide Qt ekrana bir hata penceresi açardı.
5. `samples\` klasörünü, `README.md` ile `PLAN.md`'yi ve raporu (`docs\`) ekler.
6. **Duman testi** yapar: PATH'te yalnızca Windows klasörleri varken komut satırı aracı paraları sayar ("11 nesne bulundu"),
   arayüz ekranda görünmeden açılıp bir ekran görüntüsü alır. Windows'un hata pencereleri kapalıdır: eksik DLL ya da çökme
   çıkış kodunda görünür. 60 saniyede bitmeyen program kapatılır, script durur.
7. `dist\ImageLab-0.1.0-win64.zip` dosyasını oluşturur. Girdi adlarında klasör ayırıcısı ZIP standardındaki gibi `/`'dir;
   script zip'i yeniden açıp düzenini denetler.

Paket 78 dosya ve yaklaşık 85 MB tutuyor; en büyük parçası ICU verisi (31,6 MB). Zip yaklaşık 37 MB. Başka bir bilgisayarda
zip bir klasöre çıkarılır (Tümünü ayıkla) ve `ImageLab\ImageLab.exe` çalıştırılır, kurulum gerekmez. Exe zip'in içinden
çalıştırılır ya da klasörünün dışına taşınırsa yanındaki DLL'leri ve `platforms\` klasörünü bulamaz, açılmaz.

Exe'nin simgesi ve sürüm bilgisi (Özellikler → Ayrıntılar) `apps/gui/ImageLab.rc.in` dosyasından gelir. Simge, uygulamanın
logosundan `tools/make_icon.cpp` ile 16–256 px arasında 8 boyutta üretilir.

## 15. Demo senaryosu (yaklaşık 3 dakika)

1. ImageLab'ı açın; karşılama ekranında **Örnek görüntüler…** bağlantısıyla `samples\manzara.png`'yi açın.
2. Gri tonlama → Uygula; Gauss (σ = 1,5) → Uygula; Canny. Bölünmüş karşılaştırmada çizgiyi sürükleyin.
3. Geçmiş kartında adımlar arasında gezin, Geri al / İleri al deneyin ve **Tarifi kaydet**'e basın.
4. `samples\belge.jpg` → Belge tarama: gölgeli sayfa tek tıkla siyah-beyaz olur. Yöntemi Otsu'ya çevirip farkı görün.
5. `samples\paralar.jpg` → Nesne sayma: "11 nesne bulundu".
6. `samples\gurultulu.png` → Medyan (r = 1): tuz-biber gürültüsü silinir. Gauss bulanıklığıyla karşılaştırın: Gauss noktaları
   yayar.
7. Komut satırında aynı tarifi çalıştırın: `imglib-cli samples\manzara.png --recipe tarif.txt -o sonuc.png`. Sonuç,
   arayüzden kaydedilenle aynıdır. Ardından `imglib-cli --bench` ile tek ve çok çekirdek tablosunu gösterin.

## 16. Kaynaklar

- N. Otsu, "A Threshold Selection Method from Gray-Level Histograms", *IEEE Trans. Systems, Man, and Cybernetics*, 9(1), 1979.
- J. Canny, "A Computational Approach to Edge Detection", *IEEE Trans. Pattern Analysis and Machine Intelligence*, 8(6), 1986.
- T. S. Huang, G. J. Yang, G. Y. Tang, "A Fast Two-Dimensional Median Filtering Algorithm", *IEEE Trans. Acoustics, Speech,
  and Signal Processing*, 27(1), 1979.
- C. Tomasi, R. Manduchi, "Bilateral Filtering for Gray and Color Images", *ICCV*, 1998.
- R. O. Duda, P. E. Hart, "Use of the Hough Transformation to Detect Lines and Curves in Pictures", *Communications of the
  ACM*, 15(1), 1972.
- R. W. Floyd, L. Steinberg, "An Adaptive Algorithm for Spatial Greyscale", *Proceedings of the SID*, 17(2), 1976.
- G. E. P. Box, M. E. Muller, "A Note on the Generation of Random Normal Deviates", *Annals of Mathematical Statistics*,
  29(2), 1958.
- G. L. Steele, D. Lea, C. H. Flood, "Fast Splittable Pseudorandom Number Generators" (SplitMix64), *OOPSLA*, 2014.
- R. C. Gonzalez, R. E. Woods, *Digital Image Processing*, 4. baskı, Pearson, 2018.
- G. M. Amdahl, "Validity of the Single Processor Approach to Achieving Large Scale Computing Capabilities", *AFIPS Spring
  Joint Computer Conference*, 1967.
- ITU-R BT.601, *Studio Encoding Parameters of Digital Television*: gri ton ağırlıkları 0.299 / 0.587 / 0.114.
- stb kütüphaneleri: <https://github.com/nothings/stb> · Qt 6 belgeleri: <https://doc.qt.io/qt-6/>
