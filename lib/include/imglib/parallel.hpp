#pragma once
// imglib — çok çekirdekli işleme.
//
// Görüntü işlemlerinin çoğunda her çıktı satırı ötekilerden bağımsız hesaplanır. parallelFor satır
// aralığını eşit parçalara böler; parçaları kalıcı bir iş parçacığı havuzu ve çağıran iş parçacığı
// birlikte çalıştırır (boşalan bir sonraki parçayı alır). İşçiler bir kez açılır ve iş bekler: her
// çağrıda iş parçacığı açıp kapatmanın maliyeti ödenmez. Havuz o sırada başka bir çağrıyla meşgulse
// parçalar geçici std::jthread'lerde çalışır. Bir parçanın içinden yapılan parallelFor sırayla çalışır.
// Sonuç iş parçacığı sayısından bağımsızdır: her parça yalnızca kendi satırlarını yazar.

#include <functional>

namespace imglib {

// Kullanılacak iş parçacığı sayısı; 0 = otomatik (donanımdaki mantıksal çekirdek sayısı).
// Hız ölçümünde 1 verilerek tek iş parçacığıyla karşılaştırılır. Tüm işlemler için ortaktır.
void setThreadCount(int count) noexcept;
[[nodiscard]] int threadCount() noexcept; // etkin sayı (en az 1)

// [begin, end) aralığını en fazla threadCount() parçaya bölüp fn(parçaBaşı, parçaSonu) çağırır.
// Parça başına en az `grain` öğe düşer: küçük işlerde iş parçacığı açmanın maliyeti kazancı aşmasın.
// Bir parça istisna fırlatırsa öteki parçalar bitince ilk istisna yeniden fırlatılır.
void parallelFor(int begin, int end, const std::function<void(int, int)>& fn, int grain = 1);

// Görüntü satırları için parça büyüklüğü (satır sayısı): her parçada yaklaşık 32 bin "iş birimi" olacak
// kadar satır. Satır başına iş = genişlik · kanal · cost. cost eleman başına göreli maliyettir: tablo
// bakışı gibi çok ucuz işlerde 1'den küçük (parçalar büyür), medyan penceresi gibi ağır işlerde büyük.
[[nodiscard]] int rowGrain(int width, int channels, double cost = 1.0) noexcept;

} // namespace imglib
