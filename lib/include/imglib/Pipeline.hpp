#pragma once
// imglib — filtre zinciri (Composite deseni) ve metin tarifleri.
//
// Tarif metni: her satır (ya da ';' ile ayrılmış her parça) bir adımdır, '#' sonrası yorumdur:
//     gaussian sigma=2.5
//     brightness_contrast brightness=10 contrast=1.2   # parlaklığı biraz artır
// Değerler boşluksuz anahtar=değer biçimindedir. Sayılar yerel ayardan bağımsızdır (ondalık ayırıcı
// her zaman '.'); onay kutusu parametreleri için true / false da yazılabilir.

#include <imglib/Filter.hpp>
#include <imglib/FilterRegistry.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace imglib {

// Tek adımın metin hâli: "gaussian sigma=2.5" → { "gaussian", {sigma: 2.5} }
struct StepText {
    std::string id;
    Params params;
};

// Yalnızca sözdizimini çözer (filtrenin var olup olmadığına bakmaz). Hata → std::invalid_argument
[[nodiscard]] StepText parseStepText(std::string_view text);

struct PipelineStep {
    std::shared_ptr<const Filter> filter;
    Params params; // çözülmüş (tam ve geçerli)

    [[nodiscard]] std::string toString() const; // "gaussian sigma=2.5"
};

struct StepReport {
    std::string step;    // adımın metni
    double milliseconds; // adımın süresi
    std::string message; // filtrenin mesajı (varsa)
};

struct PipelineResult {
    Image image;
    std::vector<StepReport> steps;
};

class Pipeline {
public:
    // Parametreler eklenirken doğrulanır: hatalı adım zincire hiç girmez.
    void add(std::shared_ptr<const Filter> filter, const Params& params = {});
    void add(std::string_view id, const Params& params = {}, const FilterRegistry& registry = FilterRegistry::instance());
    // "gaussian sigma=2" biçimindeki tek bir adımı ekler.
    void addStep(std::string_view text, const FilterRegistry& registry = FilterRegistry::instance());
    void append(const Pipeline& other);

    // Çok satırlı tarif metni. Hata → std::invalid_argument ("satır 3: ...").
    [[nodiscard]] static Pipeline parse(std::string_view recipe,
                                        const FilterRegistry& registry = FilterRegistry::instance());
    // parse() ile geri okunabilen metin (her adım bir satır).
    [[nodiscard]] std::string toString() const;

    // Adımları sırayla uygular, her adımın süresini ve mesajını raporlar.
    [[nodiscard]] PipelineResult run(const Image& src) const;

    [[nodiscard]] const std::vector<PipelineStep>& steps() const noexcept { return steps_; }
    [[nodiscard]] std::size_t size() const noexcept { return steps_.size(); }
    [[nodiscard]] bool empty() const noexcept { return steps_.empty(); }
    void clear() noexcept { steps_.clear(); }

private:
    std::vector<PipelineStep> steps_;
};

} // namespace imglib
