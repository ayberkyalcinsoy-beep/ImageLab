# ImageLab

C++20 ile yazılmış görüntü işleme kütüphanesi (**imglib**) ve onu kullanan Qt 6 masaüstü uygulaması (**ImageLab**).
Uygulamada bir görüntü açılır, kütüphanedeki filtreler uygulanır, sonuç yan yana gösterilir ve kaydedilir.

> Durum: geliştirme sürüyor. Fazlar ve ayrıntılı tasarım: [PLAN.md](PLAN.md)

## Bileşenler

| Hedef | Ne |
|---|---|
| `imglib` | Statik kütüphane: görüntü tipi, dosya okuma/yazma, filtreler |
| `imglib-cli` | Komut satırı aracı |
| `ImageLab` | Qt 6 masaüstü uygulaması |
| `imglib_tests` | GoogleTest birim testleri |

## Derleme (Windows, MSYS2 UCRT64)

Gerekenler: `C:\msys64` altında MSYS2 ve UCRT64 paketleri:

```text
pacman -S --needed mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-qt6-base
```

`C:\msys64\ucrt64\bin` PATH'te olmalı. Sonra proje klasöründe:

```powershell
cmake --preset release
cmake --build --preset release
ctest --preset release
```

VS Code: *CMake Tools* eklentisi presetleri kendisi bulur (`release` / `debug`).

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
```

Tarif dosyası: her satır bir adım, `#` sonrası yorum.

```text
brightness_contrast brightness=10 contrast=1.3   # biraz canlandır
posterize levels=5
flip direction=0
```

Biçimler: PNG ve JPEG (stb_image ile); BMP ve PPM/PGM (`lib/src/io/` altında elle yazılmış kodlayıcılar).
Türkçe karakterli dosya adları desteklenir.
