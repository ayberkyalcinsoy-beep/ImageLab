#pragma once
// Geri al / ileri al geçmişi.
//
//   konum 0: orijinal      konum k: ilk k adım uygulanmış hâl
//
// Her adım sonucuyla birlikte saklanır; geri / ileri almak anında olur. Konumdan sonraki adımlar
// ileri alınabilir; o konumdayken yeni bir adım uygulanırsa silinir (metin düzenleyicilerdeki gibi).
//
// Bellek sınırı aşılınca o anki konumdan en uzak ara sonuçlar atılır. Atılan bir hâle dönülürse
// en yakın saklanan önceki hâlden adımlar yeniden çalıştırılır: filtreler deterministik olduğu için
// sonuç bayt bayt aynıdır. Orijinal ve o anki görüntü hiç atılmaz.
//
// Görüntüler std::shared_ptr<const Image> ile paylaşılır: pencere ve arka plandaki önizleme aynı
// pikselleri kopyalamadan, güvenle (salt okunur) kullanır.

#include <imglib/Image.hpp>
#include <imglib/Pipeline.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

class History {
public:
    using ImagePtr = std::shared_ptr<const imglib::Image>;

    struct Record {
        imglib::PipelineStep step; // filtre + çözülmüş parametreler (tarif satırı: step.toString())
        double milliseconds = 0.0; // ilk hesaplamanın süresi
        std::string message;       // filtrenin mesajı (varsa)
    };

    static constexpr std::size_t kDefaultBudget = std::size_t{512} << 20; // 512 MiB

    explicit History(std::size_t memoryBudget = kDefaultBudget) : budget_(memoryBudget) {}

    void reset(imglib::Image original); // yeni belge: geçmiş temizlenir
    void clear() noexcept;              // belge yok

    // O anki konumun üstüne adım ekler; ileri alınabilecek adımlar silinir.
    void push(Record record, ImagePtr result);

    // Konumu değiştirir; o konumun görüntüsü hazır değilse önce hesaplanır (hata olursa konum değişmez).
    void undo();
    void redo();
    void jumpTo(std::size_t position);

    [[nodiscard]] bool hasDocument() const noexcept { return original_ != nullptr; }
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); } // ileri alınabilenler dahil
    [[nodiscard]] std::size_t position() const noexcept { return position_; }   // etkin adım sayısı
    [[nodiscard]] bool canUndo() const noexcept { return position_ > 0; }
    [[nodiscard]] bool canRedo() const noexcept { return position_ < entries_.size(); }
    [[nodiscard]] const Record& record(std::size_t index) const { return entries_.at(index).record; } // 0'dan

    [[nodiscard]] const ImagePtr& original() const noexcept { return original_; }
    [[nodiscard]] const ImagePtr& current() const noexcept; // her zaman hazır (belge yoksa boş)
    [[nodiscard]] imglib::Pipeline pipeline() const;         // etkin adımlar: tarif olarak kaydedilebilir

    [[nodiscard]] bool isCached(std::size_t position) const noexcept;
    [[nodiscard]] std::size_t memoryUsed() const noexcept; // saklanan ara sonuçlar (bayt, orijinal hariç)
    [[nodiscard]] std::size_t memoryBudget() const noexcept { return budget_; }
    [[nodiscard]] std::size_t recomputations() const noexcept { return recomputed_; } // yeniden hesaplanan adım

private:
    struct Entry {
        Record record;
        ImagePtr image; // boş: bellek için atıldı
    };

    ImagePtr materialize(std::size_t position); // konumun görüntüsü (gerekirse yeniden hesaplar)
    void trim();                                // bellek sınırını uygula

    ImagePtr original_;
    std::vector<Entry> entries_;
    std::size_t position_ = 0;
    std::size_t budget_;
    std::size_t recomputed_ = 0;
};
