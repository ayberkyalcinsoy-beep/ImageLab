# stb (üçüncü parti)

- Kaynak: <https://github.com/nothings/stb>, commit `6b5799bae8a1fe3792691ef4b72ae26434c3e799`
- `stb_image.h` v2.34: PNG / JPEG (ve TGA, GIF, PSD, ...) çözme
- `stb_image_write.h` v1.19: PNG / JPEG yazma
- Lisans: kamu malı veya MIT (seçimli), bkz. [LICENSE](LICENSE)

Yalnızca `lib/src/io/stb.cpp` içinde kullanılır; kütüphanenin dışa açık başlıklarına sızmaz.
BMP ve PNM (PPM/PGM) kodlayıcıları stb'den değil, `lib/src/io/` altında elle yazılmıştır.
