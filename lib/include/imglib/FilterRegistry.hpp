#pragma once
// imglib — filtre kayıt defteri (Factory + Registry deseni).
//
// Her filtre kimliğiyle bir kez kaydedilir. Arayüz list() ile filtreleri kategori ağacına dizer;
// komut satırı ve tarif dosyaları create(id) ile filtre üretir.
// Kayıt programın başında yapılır (registerBuiltinFilters); sonrasında yalnızca okunduğu için
// birden çok iş parçacığından okumak güvenlidir.

#include <imglib/Filter.hpp>

#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace imglib {

class FilterRegistry {
public:
    using Factory = std::function<std::unique_ptr<Filter>()>;

    // Programın ortak kayıt defteri (Meyers singleton). Testler kendi örneklerini de oluşturabilir.
    static FilterRegistry& instance();

    // Aynı kimlik ikinci kez eklenirse std::invalid_argument.
    void add(Factory make);

    template <class F>
        requires std::derived_from<F, Filter> && std::default_initializable<F>
    void add() {
        add(Factory([] { return std::make_unique<F>(); }));
    }

    [[nodiscard]] std::vector<const Filter*> list() const;     // kayıt sırasıyla
    [[nodiscard]] std::vector<std::string> categories() const; // ilk görülme sırasıyla
    [[nodiscard]] const Filter* find(std::string_view id) const noexcept;
    [[nodiscard]] const Filter& get(std::string_view id) const; // yoksa std::invalid_argument
    [[nodiscard]] std::unique_ptr<Filter> create(std::string_view id) const;
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

private:
    struct Entry {
        Factory make;
        std::unique_ptr<Filter> prototype; // list() / find() için örnek nesne
    };
    [[nodiscard]] const Entry* entry(std::string_view id) const noexcept;

    std::vector<Entry> entries_;
};

// Yerleşik filtreleri verilen kayıt defterine ekler.
void addBuiltinFilters(FilterRegistry& registry);

// Yerleşik filtreleri ortak kayıt defterine bir kez ekler; tekrar çağırmak zararsızdır (std::call_once).
// Statik kütüphanede "kendini kaydeden" global nesneleri bağlayıcı atabildiği için açık çağrı kullanılır.
void registerBuiltinFilters();

} // namespace imglib
