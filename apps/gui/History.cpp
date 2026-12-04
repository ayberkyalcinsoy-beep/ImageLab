#include "History.hpp"

#include <stdexcept>
#include <utility>

void History::reset(imglib::Image original) {
    original_ = std::make_shared<const imglib::Image>(std::move(original));
    entries_.clear();
    position_ = 0;
}

void History::clear() noexcept {
    original_.reset();
    entries_.clear();
    position_ = 0;
}

void History::push(Record record, ImagePtr result) {
    if (!original_) throw std::logic_error("History::push: açık belge yok");
    if (!result || !record.step.filter) throw std::invalid_argument("History::push: adım ya da sonuç boş");
    entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(position_), entries_.end()); // ileri alınabilenler
    entries_.push_back({std::move(record), std::move(result)});
    ++position_;
    trim();
}

void History::undo() {
    if (canUndo()) jumpTo(position_ - 1);
}

void History::redo() {
    if (canRedo()) jumpTo(position_ + 1);
}

void History::jumpTo(std::size_t position) {
    if (!original_) throw std::logic_error("History::jumpTo: açık belge yok");
    if (position > entries_.size()) throw std::out_of_range("History::jumpTo: böyle bir adım yok");
    (void)materialize(position); // önce hesapla: hata olursa konum değişmez
    position_ = position;
    trim();
}

const History::ImagePtr& History::current() const noexcept {
    return position_ == 0 ? original_ : entries_[position_ - 1].image;
}

imglib::Pipeline History::pipeline() const {
    imglib::Pipeline pipeline;
    for (std::size_t i = 0; i < position_; ++i) pipeline.add(entries_[i].record.step.filter, entries_[i].record.step.params);
    return pipeline;
}

bool History::isCached(std::size_t position) const noexcept {
    if (position == 0) return original_ != nullptr;
    return position <= entries_.size() && entries_[position - 1].image != nullptr;
}

std::size_t History::memoryUsed() const noexcept {
    std::size_t bytes = 0;
    for (const Entry& e : entries_)
        if (e.image) bytes += e.image->size() * sizeof(imglib::Image::value_type);
    return bytes;
}

History::ImagePtr History::materialize(std::size_t position) {
    if (position == 0) return original_;
    if (entries_[position - 1].image) return entries_[position - 1].image;
    std::size_t from = position - 1; // en yakın saklanan önceki hâl (0 = orijinal, her zaman var)
    while (from > 0 && !entries_[from - 1].image) --from;
    ImagePtr image = from == 0 ? original_ : entries_[from - 1].image;
    for (std::size_t k = from; k < position; ++k) {
        const imglib::PipelineStep& step = entries_[k].record.step;
        image = std::make_shared<const imglib::Image>(step.filter->run(*image, step.params).image);
        ++recomputed_;
    }
    entries_[position - 1].image = image;
    return image;
}

void History::trim() {
    while (memoryUsed() > budget_) {
        // O anki konumdan en uzak saklanan ara sonucu at (eşitlikte daha eskisini).
        std::size_t victim = 0;
        std::size_t farthest = 0;
        for (std::size_t p = 1; p <= entries_.size(); ++p) {
            if (p == position_ || !entries_[p - 1].image) continue;
            const std::size_t distance = p > position_ ? p - position_ : position_ - p;
            if (distance > farthest) {
                farthest = distance;
                victim = p;
            }
        }
        if (victim == 0) break; // yalnızca o anki görüntü kaldı: sınırı o tek başına aşıyor
        entries_[victim - 1].image.reset();
    }
}
