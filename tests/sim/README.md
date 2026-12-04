# Simülasyon taramaları

Birim testleri (`ctest`) tek tek durumları sınar. Bu üç betik ise derlenmiş programları (`imglib-cli.exe`, `ImageLab.exe`)
arka planda binlerce kez çalıştırır. Arayüz ekransız açılır (`QT_QPA_PLATFORM=offscreen`), ekranda pencere görünmez.
Betikler isteğe bağlıdır ve `ctest`'in parçası değildir.

Gerekenler:

- Release derlemesi (`cmake --build --preset release`);
- Python 3.10 ya da üstü;
- Pillow (`pip install pillow`).

| Betik | Süre | Ne yapar |
|---|---|---|
| `cli_params.py` | ~20 s | Her filtreyi varsayılan ayarla her örnekte çalıştırır. Her parametreyi en küçük ve en büyük değerinde 1×1, 1×64, 64×1, 2×3 gri, 17×13 RGBA ve 97×61 görüntülerde dener. Tek ve çok iş parçacığının aynı baytları verdiğine bakar. 1860 çalıştırma |
| `corrupt_files.py` | ~1 dk | 22 sağlam dosyadan 8771 bozuk dosya türetir. Çökme, takılma, küçük dosyadan büyük bellek ve küçük dosyadan dev görüntü olmamalı; sağlam dosyaların hepsi açılmalı |
| `corrupt_files.py --gui` | ~4 dk | Aynı dosyaların 3821'ini arayüzde açar |
| `gui_sweep.py` | ~45 s | Arayüzü sürer: her örnek × 3 karşılaştırma kipi, her filtrede arayüzün kaydettiği sonuç = komut satırının sonucu, tarif gidiş-dönüşü, 5 kayıt biçimi, tuhaf boyutlar, 14 hatalı girdi. 339 çalıştırma |

Proje kökünden çalıştırılır:

```powershell
python tests\sim\cli_params.py
python tests\sim\corrupt_files.py
python tests\sim\corrupt_files.py --gui
python tests\sim\gui_sweep.py
```

- Geçici dosyalar `build\sim\` altına yazılır.
- Her betik sonunda bir özet basar; sorun bulursa çıkış kodu 1 olur.
- `--bin <klasör>` ile başka bir derleme denenebilir. Komut satırı taramaları (`cli_params.py`, `corrupt_files.py`)
  `--bin dist\ImageLab` ile kurulumsuz paketi de dener.
- Arayüz taramaları kurulumsuz paketle çalışmaz. Pakette Qt'nin ekransız kip eklentisi (`platforms\qoffscreen.dll`)
  yoktur; olmadığında Qt her açılışta bir hata penceresi gösterir. Betik bu durumu görür ve hiçbir şey çalıştırmadan durur.
- Taramalar, çöken ya da DLL'i eksik bir süreç için Windows'un hata penceresini kapatır. Sorun yine raporda görünür.
- Bilgisayar tarama sırasında uykuya geçerse o sıradaki çalıştırmalar "takıldı" görünür. Tarama yeniden çalıştırılmalıdır.

Sonuçlar ve taramaların bulduğu hatalar için: [docs/RAPOR.md](../../docs/RAPOR.md) §11–12.
