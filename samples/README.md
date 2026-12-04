# Örnek görüntüler

ImageLab'ı denemek için 20 görüntü. Hepsi `tools/gen_samples.cpp` ile koddan çizilir: telif sorunu
yoktur, her makinede bit bit aynı çıkar. Sahneler, dosya biçimleri, kanal sayıları ve boyutlar bilerek
farklıdır.

- Arayüzde **Dosya → Örnek görüntüler…** bu klasörü açar. Dosyayı pencereye sürükleyip bırakmak da olur.
- Klasörü yeniden üretmek için:

  ```powershell
  cmake --build build/release --target imagelab_samples
  build/release/tools/imagelab_samples.exe samples
  ```

## Dosyalar

| Dosya | Biçim · boyut | Ne var | Ne denenir |
|---|---|---|---|
| `paralar.jpg` | JPEG · 960×640 | Koyu ahşap masada 11 madeni para | Nesne sayma, Otsu, Bağlı bileşenler |
| `belge.jpg` | JPEG · 900×1100 | Telefonla çekilmiş gibi gölgeli, kıvrımlı sayfa | Belge tarama, Uyarlamalı eşik |
| `hucreler.png` | PNG · 800×600 | Floresan mikroskop: 26 hücre, bitişik çiftler, toz | Nesne sayma, Morfoloji |
| `geometrik.bmp` | BMP · 480×320 | Beyaz zeminde 8 düz renkli şekil | Nesne sayma, Canny, Morfoloji |
| `manzara.png` | PNG · 960×640 | Gökyüzü, dağlar, ev, ağaç | Renk, bulanıklık ve kenar filtreleri |
| `gurultulu.png` | PNG · 960×640 | Manzara + %6 tuz-biber gürültüsü | Medyan |
| `yol.jpg` | JPEG · 960×600 | Perspektifte şeritli yol | Canny, Hough doğruları |
| `kış_manzarası.jpg` | JPEG · 1024×683 | Karlı dağlar, çamlar, kulübe, yağan kar | Medyan; adı Türkçe karakterli |
| `sisli_gol.jpg` | JPEG · 1200×800 | Sisli göl, kayık; bilerek düşük kontrastlı | Otomatik kontrast, Histogram eşitleme |
| `karanlik.jpg` | JPEG · 1024×768 | Az ışıkta çekilmiş, gürültülü natürmort | Otomatik kontrast, Gamma, Bilateral |
| `meyveler.jpg` | JPEG · 1024×768 | Aynı natürmortun iyi pozlanmış hâli | HSV, Sepya, Gri tonlama |
| `gece_sehir.jpg` | JPEG · 1280×720 | Gece şehri, hilal, suda yansıma | Gamma, Histogram eşitleme, Bilateral |
| `bulanik_tabela.png` | PNG · 900×600 | Odak dışı yol levhası | Keskinleştir, Keskinlik maskesi |
| `test_deseni.png` | PNG · 1024×768 | Bölge levhası, Siemens yıldızı, çizgi grupları, dama tahtası | Ölçekle, Döndür, Keskinleştir |
| `renk_cemberi.png` | PNG · 900×600 | HSV renk çemberi, renk çubukları, gri rampa | HSV, Negatif, Posterleştirme, Floyd–Steinberg |
| `renk_karti.ppm` | PPM · 360×240 | 24 kareli renk kartı (6 gri basamak dahil) | Gri tonlama, Sepya, Doygunluk |
| `ay_yuzeyi.pgm` | PGM · 512×512 · **1 kanal** | Kraterli ay yüzeyi | Canny, Kabartma, Otsu |
| `piksel_ikon.png` | PNG · **32×32** · saydam | Piksel sanatı fotoğraf makinesi | Yeniden boyutlandır (en yakın komşu ↔ bilineer) |
| `seffaf_etiket.png` | PNG · 480×480 · saydam | Gölgeli rozet, RGB toplamalı daireler | Saydamlık, Negatif, HSV |
| `gunbatimi_4k.jpg` | JPEG · **3840×2160** | Gün batımı, yelkenli, kuşlar | Büyük görüntüde akıcılık ve hız ölçümü |

ImageLab saydamlığı **beyaz zemine karıştırarak** açar (okunan görüntü gri ya da RGB olur). Bu yüzden
saydam iki PNG beyaz zeminde görünür; rozetin gölgesi griye döner.

## Denenecekler

Parantez içindeki sonuçlar bu görüntülerde ölçüldü.

- **Nesne sayma** (Hazır zincirler):
  - `paralar.jpg`: varsayılan ayarlarla "11 nesne bulundu".
  - `geometrik.bmp`: "8 nesne bulundu". Yön kendiliğinden "koyu nesneler" seçilir.
  - `hucreler.png`: 26 hücre var ama sayı 25 çıkar. Bölünmekte olan iki çift ince bir köprüyle bağlıdır;
    *Temizleme* (açma) bu köprüleri siler (Temizleme 1 → 23). İç içe geçmiş bir çifti ise açma ayıramaz.
    Ayırmak için sırayla şunları uygulayın: Otsu eşikleme (σ 2), Morfoloji (Aşındırma, yarıçap 6),
    Bağlı bileşenler (en küçük alan 30). Sonuç 26 olur. Toz zerreleri *En küçük alan* ile elenir.
- **Belge tarama** (`belge.jpg`): *Uyarlamalı* yöntem gölgeli köşeyi de temiz okur. *Otsu* seçilince
  tek eşik gölgeyi karartır.
- **Gürültü temizleme**:
  - `gurultulu.png`: Medyan, yarıçap 1. Gauss ile karşılaştırın: Gauss noktaları yalnızca yayar.
  - `kış_manzarası.jpg`: Medyan, yarıçap 2. Yağan kar taneleri silinir.
- **Kontrast**:
  - `sisli_gol.jpg`: Otomatik kontrast tonları açar (aralık 123–206 → 0–255).
  - `karanlik.jpg`: Otomatik kontrast renkleri geri getirir (1–52 → 0–255). *Histogram eşitleme*
    tonları daha sert yayar; gürültüyü büyütür, renkleri soldurur. Ardından Bilateral uygulayın.
- **Keskinleştirme** (`bulanik_tabela.png`): Keskinlik maskesi, σ 2,5, miktar 2.
- **Örtüşme (aliasing)** (`test_deseni.png`): Ölçekle %37 uygulayın; hem en yakın komşu hem bilineer,
  bölge levhasında ortada olmayan halkalar (moiré) üretir. Önce Gauss (σ 1,5), sonra %37 uygulayınca
  halkalar kaybolur: küçültmeden önce alçak geçiren süzgeç gerekir.
- **Renk**:
  - `meyveler.jpg`: HSV, ton +120°. Kırmızı elma yeşile, yeşil elma maviye döner.
  - `renk_cemberi.png`: ton kaydırınca çember döner. Gri tonlama, tonların gerçek parlaklığını gösterir.
- **Kenar ve doğru**:
  - `yol.jpg`: Hough doğruları ("3 doğru bulundu": iki yol kenarı ve ufuk).
  - `ay_yuzeyi.pgm`: Canny krater kenarlarını bulur. Tek kanallı görüntünün yolunu da dener.
- **Büyütme** (`piksel_ikon.png`): Yeniden boyutlandır 512×512. En yakın komşu pikselleri keskin tutar,
  bilineer bulanıklaştırır.
- **Hız** (`gunbatimi_4k.jpg`):

  ```powershell
  imglib-cli samples/gunbatimi_4k.jpg --bench -f "median radius=2"
  ```

  Bu komut tek ve çok iş parçacıklı süreyi karşılaştırır. Geliştirme makinesinde 16 iş parçacığıyla
  ≈ 6,8× hızlanma ölçüldü; sonuç işlemciye göre değişir.
