// Filtre kayıt defteri.
#include <imglib/FilterRegistry.hpp>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace imglib {

FilterRegistry& FilterRegistry::instance() {
    static FilterRegistry registry; // C++11'den beri ilk kullanımda iş parçacığı güvenli kurulur
    return registry;
}

void FilterRegistry::add(Factory make) {
    if (!make) throw std::invalid_argument("FilterRegistry::add: fabrika boş");
    std::unique_ptr<Filter> prototype = make();
    if (!prototype) throw std::invalid_argument("FilterRegistry::add: fabrika filtre üretmedi");
    if (entry(prototype->id()) != nullptr)
        throw std::invalid_argument("FilterRegistry::add: '" + prototype->id() + "' zaten kayıtlı");
    entries_.push_back(Entry{std::move(make), std::move(prototype)});
}

std::vector<const Filter*> FilterRegistry::list() const {
    std::vector<const Filter*> out;
    out.reserve(entries_.size());
    for (const Entry& e : entries_) out.push_back(e.prototype.get());
    return out;
}

std::vector<std::string> FilterRegistry::categories() const {
    std::vector<std::string> out;
    for (const Entry& e : entries_)
        if (std::find(out.begin(), out.end(), e.prototype->category()) == out.end())
            out.push_back(e.prototype->category());
    return out;
}

const FilterRegistry::Entry* FilterRegistry::entry(std::string_view id) const noexcept {
    for (const Entry& e : entries_)
        if (e.prototype->id() == id) return &e;
    return nullptr;
}

const Filter* FilterRegistry::find(std::string_view id) const noexcept {
    const Entry* e = entry(id);
    return e != nullptr ? e->prototype.get() : nullptr;
}

const Filter& FilterRegistry::get(std::string_view id) const {
    if (const Filter* f = find(id)) return *f;
    throw std::invalid_argument("bilinmeyen filtre: '" + std::string(id) + "'");
}

std::unique_ptr<Filter> FilterRegistry::create(std::string_view id) const {
    if (const Entry* e = entry(id)) return e->make();
    throw std::invalid_argument("bilinmeyen filtre: '" + std::string(id) + "'");
}

} // namespace imglib
