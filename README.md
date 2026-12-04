# ImageLab

C++20 ile yazılmış görüntü işleme kütüphanesi (**imglib**) ve onu kullanan Qt 6 masaüstü uygulaması (**ImageLab**).
Uygulamada bir görüntü açılır, kütüphanedeki filtreler uygulanır, sonuç yan yana gösterilir ve kaydedilir.
Görüntü işleme kodunun tamamı projeye ait: OpenCV yok, Qt yalnızca pencere ve gösterim için.

![ImageLab: sisli göl fotoğrafına otomatik kontrast, bölünmüş karşılaştırma](docs/img/arayuz.png)

> Durum: sürüm 0.1.0, tüm fazlar tamamlandı. **Rapor** (mimari, algoritmalar ve formülleri, performans, testler):
> [docs/RAPOR.md](docs/RAPOR.md) · fazlar ve tasarım kararları: [PLAN.md](PLAN.md)

## Bileşenler

| Hedef | Ne |
|---|---|
| `imglib` | Statik kütüphane: görüntü tipi, dosya okuma/yazma, filtreler |
| `imglib-cli` | Komut satırı aracı |
| `ImageLab` | Qt 6 masaüstü uygulaması (arayüz bileşenleri `imagelab_gui` kütüphanesinde) |
| `imglib_tests` | GoogleTest birim testleri |
| `imagelab_gui_tests` | Qt Test arayüz testleri (pencere ekransız açılır, kullanıcı gibi sürülür) |
| `imagelab_samples` | `samples/` klasöründeki deneme görüntülerini kodla üretir (`tools/gen_samples.cpp`) |
| `imagelab_icon` | Uygulama simgesini (`apps/gui/resources/ImageLab.ico`) logodan üretir (`tools/make_icon.cpp`) |

## Filtreler

10 kategoride 39 filtre. Arayüz ve komut satırı aynı kayıt defterini kullanır: her filtre iki tarafta da aynı kimlikle
çalışır, parametreleri `imglib-cli --list` gösterir.

| Kategori | Filtreler (kimlik) |
|---|---|
| Hazır zincirler | belge tarama `document_scan` · nesne sayma `count_objects` |
| Renk | gri tonlama `grayscale` · negatif `invert` · parlaklık/kontrast `brightness_contrast` · gamma `gamma` · ton/doygunluk `hsv` · eşikleme `threshold` · sepya `sepia` · posterleştirme `posterize` |
| Geometri | çevir `flip` · 90° döndür `rotate` · serbest açıyla döndür `rotate_free` · kırp `crop` · ölçekle `scale` · yeniden boyutlandır `resize` |
| Bulanıklaştırma | kutu `box_blur` · Gauss `gaussian` · medyan `median` · kenar koruyan `bilateral` |
| Keskinleştirme | keskinleştir `sharpen` · keskinlik maskesi `unsharp` |
| Kenar bulma | Sobel `sobel` · Prewitt `prewitt` · Canny `canny` · Laplace `laplacian` · kabartma `emboss` · Hough doğruları `hough` |
| Histogram | histogram eşitleme `equalize` · otomatik kontrast `auto_contrast` |
| Bölütleme | Otsu eşikleme `otsu` · uyarlamalı eşikleme `adaptive_threshold` · morfoloji `morphology` · bağlı bileşenler `components` |
| Efekt | gürültü ekle `noise` · Floyd–Steinberg `dither` · piksel mozaik `pixelate` · vinyet `vignette` |
| Konvolüsyon | özel 3×3 çekirdek `kernel3x3` |

**Hazır zincirler** tek adımda birkaç işlem yapar:
- **Belge tarama:** gri → hafif Gauss → uyarlamalı eşik (gölgeli sayfada da temiz) ya da Otsu → siyah-beyaz sayfa.
- **Nesne sayma:** gri → Gauss → Otsu eşiği → açma (gürültü ve ince köprüler silinir) → bağlı bileşen etiketleme.
  Nesneler numaralanır ve renklenir; "11 nesne bulundu · Otsu eşiği 117 · açık nesneler" gibi bir sonuç yazılır.
  Nesnelerin zeminden açık mı koyu mu olduğu kendiliğinden seçilir (az olan sınıf nesnedir).

Komşuluk filtrelerinde görüntü kenarının nasıl doldurulacağı seçilebilir: uzat (en yakın piksel), yansıt ya da sıfır.
Kutu bulanıklığının hızı yarıçaptan bağımsızdır (kayan toplam); Gauss iki 1B geçişle, medyan kayan histogramla hesaplanır.

## Örnek görüntüler

`samples/` klasöründe denemek için 20 görüntü var: paralar, gölgeli belge, manzara, gürültülü manzara, perspektifte yol,
mikroskop hücreleri, gece şehri, sisli göl, renk çemberi, test deseni (zone plate, Siemens yıldızı), bulanık tabela,
meyveler, karanlık fotoğraf, 32 × 32 piksel simge, saydam etiket, ay yüzeyi (gri PGM), geometrik şekiller (BMP),
karlı manzara (Türkçe adlı dosya), 4K gün batımı ve renk kartı (PPM). Biçimler PNG, JPEG, BMP, PGM, PPM; gri, RGB ve
saydam (RGBA). Hangi görüntüde hangi filtrenin denenebileceği [samples/README.md](samples/README.md) dosyasında.

Arayüzde **Dosya → Örnek görüntüler…** ya da karşılama ekranındaki bağlantı klasörü açar. Görüntülerin hepsi kodla
çizilir (dış kaynak yok), yeniden üretmek için:

```powershell
build\release\tools\imagelab_samples.exe samples
```

## Derleme (Windows, MSYS2 UCRT64)

Gerekenler: `C:\msys64` altında MSYS2 ve UCRT64 paketleri:

```text
pacman -S --needed mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-qt6-base
pacman -S --needed mingw-w64-ucrt-x86_64-qt6-translations   # isteğe bağlı: Qt diyalogları Türkçe
```

`C:\msys64\ucrt64\bin` PATH'te olmalı. Sonra proje klasöründe:

```powershell
cmake --preset release
cmake --build --preset release
ctest --preset release
```

VS Code: *CMake Tools* eklentisi presetleri kendisi bulur (`release` / `debug`).

## Kurulumsuz paket (başka bilgisayar için)

`build\` altındaki exe'ler Qt ve MSYS2 DLL'lerini PATH'ten bulur: yalnızca `C:\msys64\ucrt64\bin` PATH'teyken
(derlemenin yapıldığı bilgisayarda) çalışır.
Başka bir Windows bilgisayarda çalışacak paket için:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\deploy.ps1
```

Script derler, testleri çalıştırır ve `dist\ImageLab\` klasörüne iki programı, Qt DLL'lerini ve eklentilerini, MSYS2'den
gelen bağımlılıkları (`objdump` ile taranır), örnek görüntüleri, bu dosyayı ve raporu koyar. Her DLL'in pakette ya da
Windows'ta bulunduğuna bakar; eksik varsa paketi hiç çalıştırmadan durur. Sonra PATH'te MSYS2 yokken paketi dener (komut
satırı paraları sayar, arayüz ekranda görünmeden açılıp ekran görüntüsü alır) ve `dist\ImageLab-0.1.0-win64.zip` dosyasını
oluşturur.

Kullanım: zip'i bir klasöre çıkarın (sağ tık → **Tümünü ayıkla**), `ImageLab\ImageLab.exe`'yi çalıştırın. Kurulum ya da
yönetici izni gerekmez. 64 bit Windows 10 ya da 11 gerekir.

- Exe'yi zip'in içinden çalıştırmayın, klasörünün dışına da taşımayın. Yanındaki DLL'ler ve `platforms\` klasörü olmadan
  Windows "DLL bulunamadı", Qt "no Qt platform plugin could be initialized" hatası verir.
- Masaüstünden açmak için kısayol oluşturun: exe'ye sağ tık → **Gönder → Masaüstü (kısayol oluştur)**.
- Zip internetten indirildiyse Windows SmartScreen "Windows bilgisayarınızı korudu" diyebilir, çünkü exe imzasız.
  **Ek bilgi → Yine de çalıştır** ile açılır. Uyarı çıkmasın diye zip'i çıkarmadan önce: zip'e sağ tık → Özellikler →
  **Engellemeyi kaldır**.
`-SkipBuild` hazır derlemeyi, `-SkipTests` testleri, `-SkipSmokeTest` denemeyi atlar.

## Masaüstü uygulaması

Derlenen uygulama: `build\release\apps\gui\ImageLab.exe` (kurulumsuz paketteki: `dist\ImageLab\ImageLab.exe`)

Pencere dört bölümden oluşur: solda filtreler, ortada tuval, sağda denetçi (histogram, ayarlar, geçmiş),
altta durum çubuğu. Koyu, renksiz gri bir tema kullanılır: görüntünün renkleri çevreden etkilenmeden
değerlendirilir; tek vurgu rengi seçimi ve birincil eylemi gösterir.

- **Açmak:** Dosya → Aç (Ctrl+O), pencereye sürükleyip bırakma ya da karşılama ekranındaki son açılanlar.
  Görüntü yokken tuvalde bırakma alanı, **Örnek görüntüyle başla** ve kısayollar görünür.
- **Filtre seçmek:** soldaki ağaçtan (arama: Ctrl+F). Kategoriler açılıp kapanır, filtre sayısını gösterir;
  açık bırakılanlar sonraki açılışta hatırlanır. Ayarlar filtrenin parametrelerinden kendiliğinden oluşur:
  kaydırıcı + sayı kutusu, onay kutusu, açılır liste, 3 × 3 çekirdek için kutu ızgarası.
- **Karşılaştırmak:** **Bölünmüş** (B): çizginin solunda girdi, sağında sonuç; çizgi sürüklenir.
  **Yan yana** (Y). **Tek** (T): yalnız sonuç, düğme basılı tutulunca girdi. Sonucun boyu değişirse
  (ör. yeniden boyutlandırma) yan yana gösterilir. Tekerlek imlecin altındaki noktaya yakınlaştırır,
  sürükleme kaydırır, çift tık %100 ↔ sığdır; tüm görünümler aynı yere aynı ölçekte bakar.
- **Önizleme** arka planda hesaplanır, pencere donmaz. **Canlı önizleme** açıkken ayar değiştikçe sonuç
  yenilenir; kapalıyken **Önizle** (F5).
- **Uygula** (Ctrl+Enter ya da filtreye çift tık): sonuç yeni girdi olur, filtreler zincirlenir.
  **Geçmiş** kartında her adım listelenir: bir adıma tıklayınca o ana dönülür; Geri al (Ctrl+Z) /
  İleri al (Ctrl+Y); **Orijinale dön**. Geri alınan adımlar silinmez, eğik yazıyla görünür.
- **Histogram:** sonuç dolu alan, girdi turuncu çizgi; RGB kipinde kanallar ayrı; **log** ölçeği.
  Altında ortalama (girdiye göre farkıyla), standart sapma ve aralık.
- **Durum çubuğu:** imlecin altındaki pikselin girdideki ve sonuçtaki değerleri, boyut, filtrenin süresi, adım sayısı.
- **Kaydet** (Ctrl+S) görünen sonucu yazar; JPEG için kalite sorulur.
- **Tarifi kaydet / Tarif uygula** (geçmiş kartındaki simgeler): adımlar komut satırının okuduğu tarif
  biçiminde yazılır ve okunur. Arayüzde üretilen sonuç, aynı tarifle `imglib-cli`'nin ürettiğiyle bayt bayt aynıdır.

Ayarlar (son açılanlar, karşılaştırma kipi, açık kategoriler, son klasör) `%APPDATA%\ImageLab\ImageLab.ini`
dosyasında tutulur.

Uygulama komut satırından da sürülebilir (otomatik kontrol ve ekran görüntüleri için):

```powershell
ImageLab foto.jpg                                   # açarak başla
ImageLab --sample --filter "sepia amount=0.8"       # örnek görüntü + seçili filtre
ImageLab foto.jpg --apply grayscale --filter "threshold level=110" --screenshot ekran.png
ImageLab foto.jpg --recipe tarif.txt --save sonuc.png --save-recipe tarif2.txt
ImageLab --sample --filter sepia --compare side --settings-dir deneme --screenshot ekran.png
```

Sıra: aç → `--recipe` → `--apply`… → `--filter` → `--save` / `--save-recipe` → `--screenshot`
(pencereyi ekranda göstermeden çizer, kaydeder ve çıkar; bir adım hata verirse çıkış kodu 1).
`--compare split|side|single` karşılaştırma kipini seçer; `--settings-dir` ayarları başka bir klasörde tutar
(kullanıcının ayarlarına dokunmadan denemek için). `--screenshot` ile açılan dosyalar son açılanlara yazılmaz.

## Komut satırı aracı

Derlenen araç: `build\release\apps\cli\imglib-cli.exe`

```powershell
imglib-cli foto.jpg -o foto.png          # biçim dönüştür (biçim uzantıdan seçilir)
imglib-cli foto.png -o kucuk.jpg -q 60   # JPEG kalitesi 1-100
imglib-cli --info foto.jpg               # boyut, kanal, kanal ortalamaları
imglib-cli --list                        # filtreler ve parametreleri

# filtre zinciri: -f adımları sırayla uygulanır, her adımın süresi yazdırılır
imglib-cli foto.jpg -f grayscale -f "gamma gamma=1.8" -o sonuc.png
imglib-cli foto.jpg --recipe tarif.txt -o sonuc.png

# tuz-biber gürültüsünü sil, sonra kenarları bul
imglib-cli gurultulu.png -f "median radius=1" -f "gaussian sigma=1.5" -f sobel -o kenarlar.png
# soluk fotoğrafı canlandır: uçlardan %1 kırparak kontrastı ger, sonra hafif keskinleştir
imglib-cli soluk.jpg -f "auto_contrast clip=1" -f "unsharp sigma=1.5 amount=0.8" -o canli.jpg
```

Tarif dosyası: her satır bir adım, `#` sonrası yorum.

```text
brightness_contrast brightness=10 contrast=1.3   # biraz canlandır
posterize levels=5
flip direction=0
```

Seçenekli parametreler sıra numarasıyla verilir (`interp=0`); her seçeneğin numarasını `--list` gösterir.

```powershell
imglib-cli samples\paralar.jpg -f count_objects -o sayim.png      # 11 nesne bulundu · Otsu eşiği 117 · açık nesneler
imglib-cli samples\belge.jpg -f document_scan -o tarama.png       # gölgeli sayfa → siyah-beyaz
imglib-cli samples\yol.jpg -f hough -o yol_dogrular.png           # 3 doğru bulundu
```

Biçimler: PNG ve JPEG (stb_image ile); BMP ve PPM/PGM (`lib/src/io/` altında elle yazılmış kodlayıcılar).
Türkçe karakterli dosya adları desteklenir. Saydam (RGBA) görüntüler okunurken beyaz zemine oturtulur.

## Çok çekirdek

Filtreler satırları iş parçacıklarına böler; sonuç iş parçacığı sayısından bağımsızdır (bayt bayt aynı).
`--threads N` sayıyı sabitler (0 = otomatik, çekirdek sayısı). `--bench` her filtreyi tek ve çok iş parçacığıyla ölçer:

```powershell
imglib-cli --bench                                         # 1920×1080 yapay görüntü, bütün filtreler
imglib-cli foto.jpg --bench -f "median radius=3" -f canny --repeat 5
```

```text
Hız ölçümü: yapay test görüntüsü, 1920×1080, 3 kanal · her ölçüm 5 kez, en iyisi alınır · varsayılan ayarlar

adım                  1 iş parçacığı    16 iş parçacığı   hızlanma
median                      249.2 ms            21.8 ms      11.4×
bilateral                  1399.4 ms           164.0 ms       8.5×
rotate_free                  46.8 ms             5.8 ms       8.0×
hsv                          52.3 ms             8.0 ms       6.6×
gaussian                     23.6 ms             6.1 ms       3.9×
…
toplam                     2244.2 ms           393.8 ms       5.7×
```

Ağır, satırları bağımsız filtreler 6–11 kat hızlanır. Floyd–Steinberg ve bağlı bileşen etiketleme algoritma gereği
sıralıdır. Ölçümün tamamı ve nedenleri: [docs/RAPOR.md](docs/RAPOR.md) §8.

## Testler

`ctest --preset release`: 173 test. Kütüphane için 160 GoogleTest (özellik testleri, yavaş başvuru uygulamalarıyla
karşılaştırma, iş parçacığı sayısından bağımsızlık, dosya gidiş-dönüşleri, hatalı ve bozuk girdiler), komut satırı için 12 test
ve pencereyi ekransız sürerek kullanıcı gibi tıklayan 33 Qt Test arayüz testi. Ayrıntı: [docs/RAPOR.md](docs/RAPOR.md) §11.

`tests/sim/` içindeki üç tarama betiği gerçek programları arka planda binlerce kez çalıştırır. İsteğe bağlıdır ve Python 3 ile
Pillow ister. Taramalar şunları sınar:

- filtrelerin uç değerleri;
- 8771 bozuk dosya;
- ekransız sürülen arayüzün sonuçlarının komut satırıyla aynı olması.

Nasıl çalıştırılacağı [tests/sim/README.md](tests/sim/README.md) dosyasında.

## Ekran görüntüleri

| | |
|---|---|
| ![Nesne sayma](docs/img/arayuz_nesne_sayma.png) | ![Belge tarama](docs/img/arayuz_belge_tarama.png) |
| Nesne sayma, yan yana karşılaştırma | Belge tarama: gölgeli sayfa → siyah-beyaz |
| ![Geçmiş](docs/img/arayuz_gecmis.png) | ![Karşılama ekranı](docs/img/arayuz_karsilama.png) |
| Geçmiş: Gauss → gri → Canny, üstüne negatif önizleme | Karşılama ekranı |
