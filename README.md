# ImageLab

C++20 ile yazılmış görüntü işleme kütüphanesi (**imglib**) ve onu kullanan Qt 6 masaüstü uygulaması (**ImageLab**).
Uygulamada bir görüntü açılır, kütüphanedeki filtreler uygulanır, sonuç yan yana gösterilir ve kaydedilir.

> Durum: geliştirme sürüyor. Fazlar ve ayrıntılı tasarım: [PLAN.md](PLAN.md)

## Bileşenler

| Hedef | Ne |
|---|---|
| `imglib` | Statik kütüphane: görüntü tipi, dosya okuma/yazma, filtreler |
| `imglib-cli` | Komut satırı aracı |
| `ImageLab` | Qt 6 masaüstü uygulaması (arayüz bileşenleri `imagelab_gui` kütüphanesinde) |
| `imglib_tests` | GoogleTest birim testleri |
| `imagelab_gui_tests` | Qt Test arayüz testleri (pencere ekransız açılır, kullanıcı gibi sürülür) |

## Filtreler

7 kategoride 24 filtre. Arayüz ve komut satırı aynı kayıt defterini kullanır: her filtre iki tarafta da aynı kimlikle
çalışır, parametreleri `imglib-cli --list` gösterir.

| Kategori | Filtreler (kimlik) |
|---|---|
| Renk | gri tonlama `grayscale` · negatif `invert` · parlaklık/kontrast `brightness_contrast` · gamma `gamma` · eşikleme `threshold` · sepya `sepia` · posterleştirme `posterize` |
| Geometri | çevir `flip` · 90° döndür `rotate` · kırp `crop` · ölçekle `scale` · yeniden boyutlandır `resize` |
| Bulanıklaştırma | kutu `box_blur` · Gauss `gaussian` · medyan `median` |
| Keskinleştirme | keskinleştir `sharpen` · keskinlik maskesi `unsharp` |
| Kenar bulma | Sobel `sobel` · Prewitt `prewitt` · Laplace `laplacian` · kabartma `emboss` |
| Histogram | histogram eşitleme `equalize` · otomatik kontrast `auto_contrast` |
| Konvolüsyon | özel 3×3 çekirdek `kernel3x3` |

Komşuluk filtrelerinde görüntü kenarının nasıl doldurulacağı seçilebilir: uzat (en yakın piksel), yansıt ya da sıfır.
Kutu bulanıklığının hızı yarıçaptan bağımsızdır (kayan toplam); Gauss iki 1B geçişle, medyan kayan histogramla hesaplanır.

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

## Masaüstü uygulaması

Derlenen uygulama: `build\release\apps\gui\ImageLab.exe`

- Soldaki ağaçtan bir filtre seçilir (arama kutusuyla süzülebilir). Ayar paneli filtrenin parametrelerinden
  kendiliğinden oluşur: kaydırıcı + sayı kutusu, onay kutusu, açılır liste.
- Solda girdi, sağda sonuç. **Canlı önizleme** açıkken ayar değiştikçe sonuç yenilenir; kapalıyken **Önizle** (F5).
- **Uygula** (Ctrl+Enter ya da filtreye çift tık): sonuç yeni girdi olur, filtreler zincirlenir.
  **Orijinale dön** uygulanan tüm adımları geri alır.
- **Kaydet** (Ctrl+S) sağdaki sonucu yazar; JPEG için kalite sorulur.
- **Tarifi kaydet / Tarif uygula**: adımlar komut satırının okuduğu tarif biçiminde yazılır ve okunur.
  Arayüzde üretilen sonuç, aynı tarifle `imglib-cli`'nin ürettiğiyle bayt bayt aynıdır.
- **Dosya → Örnek görüntü**: elde görüntü yokken filtreleri denemek için.

Uygulama komut satırından da sürülebilir (otomatik kontrol ve ekran görüntüleri için):

```powershell
ImageLab foto.jpg                                   # açarak başla
ImageLab --sample --filter "sepia amount=0.8"       # örnek görüntü + seçili filtre
ImageLab foto.jpg --apply grayscale --filter "threshold level=110" --screenshot ekran.png
ImageLab foto.jpg --recipe tarif.txt --save sonuc.png --save-recipe tarif2.txt
```

Sıra: aç → `--recipe` → `--apply`… → `--filter` → `--save` / `--save-recipe` → `--screenshot`
(pencereyi ekranda göstermeden çizer, kaydeder ve çıkar; bir adım hata verirse çıkış kodu 1).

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

Biçimler: PNG ve JPEG (stb_image ile); BMP ve PPM/PGM (`lib/src/io/` altında elle yazılmış kodlayıcılar).
Türkçe karakterli dosya adları desteklenir.
