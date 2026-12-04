#pragma once
// imglib — bölütleme: otomatik eşikleme (Otsu, uyarlamalı), morfoloji ve bağlı bileşen etiketleme.
//
// İkili görüntü: tek kanal, 0 = zemin, 0 dışı = ön plan (eşikleme işlevleri 0 / 255 üretir).
// Tipik zincir: gri → Gauss → eşik → açma (gürültüyü sil) → bileşenleri say.

#include <imglib/Image.hpp>
#include <imglib/ops/histogram.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace imglib::ops {

// --- eşikleme

// Otsu: pikselleri iki sınıfa ayıran ve sınıflar arası varyansı en büyük yapan eşik.
// Dönen değer threshold() içindir: değeri ≥ seviye olan pikseller beyaz olur. Aynı varyansı veren
// birden çok eşik varsa (iki küme arasındaki boş ton aralığı) ortadaki seçilir. Tek tonlu görüntüde 128.
[[nodiscard]] int otsuLevel(const Histogram& h);

// Uyarlamalı eşik: her piksel kendi (2r+1)² komşuluğunun ortalamasıyla karşılaştırılır; ortalamadan
// `offset` kadar koyu olanlar siyah (0), ötekiler beyaz (255). Gölgeli belgede tek eşik sayfanın bir
// kısmını karartır; yerel ortalama ise ışık değişimini izler. Çıktı tek kanal.
[[nodiscard]] Image adaptiveThreshold(const Image& src, int radius, double offset);

// --- morfoloji (her renk kanalı ayrı işlenir; alfa değişmez)

enum class MorphOp {
    Erode,  // aşındırma: penceredeki en küçük değer, parlak bölgeler incelir
    Dilate, // genişletme: en büyük değer, parlak bölgeler kalınlaşır
    Open,   // açma = aşındır → genişlet: küçük parlak lekeler ve ince köprüler silinir
    Close   // kapama = genişlet → aşındır: küçük koyu delikler ve çatlaklar dolar
};
enum class MorphShape {
    Square, // (2r+1)²: ayrılabilir, önce satırlar sonra sütunlar
    Disk    // dx² + dy² ≤ r² + r: yuvarlak nesnelerin biçimini daha iyi korur
};
inline constexpr int kMaxMorphRadius = 50;

// Pencere görüntü dışına taşınca yalnızca içeride kalan kısmı sayılır (kenar pikselini tekrarlamakla aynı).
[[nodiscard]] Image morphology(const Image& src, MorphOp op, int radius, MorphShape shape = MorphShape::Square);

// --- bağlı bileşenler

enum class Connectivity {
    Four = 4, // yalnızca yatay / dikey komşular
    Eight = 8 // köşegenler de: çapraz değen pikseller aynı bileşen
};

struct ComponentStats {
    int area = 0; // piksel sayısı
    int left = 0; // kapsayan dikdörtgen (sınırlar dahil)
    int top = 0;
    int right = 0;
    int bottom = 0;
    double cx = 0.0; // ağırlık merkezi
    double cy = 0.0;
};

struct Labeling {
    int width = 0;
    int height = 0;
    std::vector<int> labels;                // satır satır; 0 = zemin, 1 … count() bileşen numarası
    std::vector<ComponentStats> components; // components[i] → numarası i + 1 olan bileşen

    [[nodiscard]] int count() const noexcept { return static_cast<int>(components.size()); }
    [[nodiscard]] int at(int x, int y) const {
        return labels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
    }
};

// İkili görüntüdeki bağlı bileşenler (ön plan: kanal 0 ≠ 0). İki geçişli birleşim-bul (union-find):
// ilk geçişte her piksel sol / üst komşularının etiketini alır, çakışan etiketler birleştirilir; ikinci
// geçişte her etiket kökene çevrilir. Alanı minArea'dan küçük bileşenler zemine katılır. Numaralar,
// bileşenin satır taramasındaki ilk pikseline göre artar (sonuç belirleyicidir).
[[nodiscard]] Labeling labelComponents(const Image& binary, Connectivity connectivity = Connectivity::Eight,
                                       int minArea = 1);

// Bileşen rengi: ardışık numaralar ton çemberinde altın oranla ilerler, komşu numaralar belirgin farklıdır.
[[nodiscard]] std::array<std::uint8_t, 3> labelColor(int label) noexcept;
// Siyah zemin üzerinde her bileşen kendi renginde (RGB).
[[nodiscard]] Image colorizeLabels(const Labeling& labeling);
// Girdi görüntünün üzerine: bileşenler yarı saydam renkle boyanır, kapsayan dikdörtgenleri çizilir (RGB).
[[nodiscard]] Image overlayLabels(const Image& src, const Labeling& labeling);

} // namespace imglib::ops
