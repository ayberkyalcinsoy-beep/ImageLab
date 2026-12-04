#pragma once
// Önizlemeyi arka planda (Qt iş parçacığı havuzunda) hesaplar: pencere büyük görüntülerde de donmaz.
//
// Aynı anda en çok bir iş çalışır. Çalışırken gelen istekler birikmez, yalnızca en sonuncusu bekler
// ("son istek kazanır"): kaydırıcı sürüklenirken ara değerlerin hepsi hesaplanmaz. Biten her işin
// sonucu sıra numarasıyla birlikte finished() ile yayınlanır; numaralar artan sırada gelir.
// Hangi sonucun gösterileceğine (eski mi, başka bir girdi için mi) çağıran karar verir.
//
// İş parçacığı güvenliği: işe giden her şey kopyadır ya da salt okunurdur (girdi görüntüsü
// shared_ptr<const Image>, filtre kayıt defterindeki değişmez nesne, parametreler kopya).

#include "HistogramView.hpp"

#include <imglib/Filter.hpp>
#include <imglib/Image.hpp>

#include <QFutureWatcher>
#include <QObject>

#include <memory>
#include <optional>
#include <string>

struct PreviewRequest {
    const imglib::Filter* filter = nullptr;
    imglib::Params params;
    std::shared_ptr<const imglib::Image> input;
    quint64 serial = 0; // istek sırası
};

struct PreviewResult {
    PreviewRequest request;
    std::shared_ptr<const imglib::Image> image; // hata olduysa boş
    std::string message;                        // filtrenin mesajı
    std::string error;                          // hata metni (boşsa başarılı)
    double milliseconds = 0.0;                  // yalnızca filtrenin süresi
    HistogramData histogram;                    // sonucun histogramı (aynı iş parçacığında)
};

class Previewer : public QObject {
    Q_OBJECT

public:
    explicit Previewer(QObject* parent = nullptr);
    ~Previewer() override; // çalışan iş bitene kadar bekler: hiçbir iş bu nesneden uzun yaşamaz

    // Asenkron: iş çalışıyorsa istek bekletilir (önceki bekleyenin yerine geçer). Sıra numarası döner.
    quint64 request(const imglib::Filter* filter, imglib::Params params, std::shared_ptr<const imglib::Image> input);

    // Eşzamanlı: bekleyen isteği siler, çalışan işi bekler ve sonucu döndürür. Çalışan iş aynı istekse
    // onun sonucu kullanılır, değilse istek bu iş parçacığında hesaplanır.
    PreviewResult computeNow(const imglib::Filter* filter, imglib::Params params,
                             std::shared_ptr<const imglib::Image> input);

    void cancelPending() noexcept { pending_.reset(); }
    [[nodiscard]] bool isBusy() const;

    // İşin kendisi (herhangi bir iş parçacığında çalışabilir; istisna fırlatmaz).
    [[nodiscard]] static PreviewResult compute(PreviewRequest request);

signals:
    void finished(const PreviewResult& result);
    void busyChanged(bool busy);

private:
    void start(PreviewRequest request);
    void setBusy(bool busy);

    QFutureWatcher<PreviewResult>* running_ = nullptr; // her işe ayrı izleyici (eski işin olayı karışmasın)
    PreviewRequest runningRequest_;
    std::optional<PreviewRequest> pending_;
    quint64 serial_ = 0;
    bool busy_ = false;
};
