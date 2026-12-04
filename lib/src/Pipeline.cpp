// Filtre zinciri ve tarif metni ayrıştırma.
#include <imglib/Pipeline.hpp>

#include <chrono>
#include <stdexcept>
#include <utility>

namespace imglib {
namespace {

constexpr bool isBlank(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && isBlank(s.front())) s.remove_prefix(1);
    while (!s.empty() && isBlank(s.back())) s.remove_suffix(1);
    return s;
}

std::vector<std::string_view> splitBlank(std::string_view s) {
    std::vector<std::string_view> tokens;
    std::size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && isBlank(s[i])) ++i;
        const std::size_t start = i;
        while (i < s.size() && !isBlank(s[i])) ++i;
        if (i > start) tokens.push_back(s.substr(start, i - start));
    }
    return tokens;
}

double parseValue(const std::string& key, std::string_view text) {
    if (text == "true") return 1.0;
    if (text == "false") return 0.0;
    if (const auto v = parseNumber(text)) return *v;
    throw std::invalid_argument("'" + key + "' için sayı bekleniyordu, '" + std::string(text) +
                                "' verildi (ondalık ayırıcı nokta: 1.5)");
}

} // namespace

StepText parseStepText(std::string_view text) {
    const std::vector<std::string_view> tokens = splitBlank(text);
    if (tokens.empty()) throw std::invalid_argument("boş adım");
    StepText step;
    step.id = std::string(tokens[0]);
    for (std::size_t i = 1; i < tokens.size(); ++i) {
        const std::string_view token = tokens[i];
        const std::size_t eq = token.find('=');
        if (eq == std::string_view::npos || eq == 0 || eq + 1 == token.size())
            throw std::invalid_argument("'" + std::string(token) + "' anahtar=değer biçiminde olmalı");
        const std::string key(token.substr(0, eq));
        if (step.params.count(key) != 0) throw std::invalid_argument("'" + key + "' iki kez verildi");
        step.params.emplace(key, parseValue(key, token.substr(eq + 1)));
    }
    return step;
}

std::string PipelineStep::toString() const {
    std::string s = filter->id();
    for (const ParamSpec& spec : filter->params()) { // tanım sırasıyla (okunaklı)
        const auto it = params.find(spec.key);
        if (it != params.end()) s += " " + spec.key + "=" + formatNumber(it->second);
    }
    return s;
}

void Pipeline::add(std::shared_ptr<const Filter> filter, const Params& params) {
    if (!filter) throw std::invalid_argument("Pipeline::add: filtre boş");
    Params resolved = filter->resolve(params);
    steps_.push_back(PipelineStep{std::move(filter), std::move(resolved)});
}

void Pipeline::add(std::string_view id, const Params& params, const FilterRegistry& registry) {
    add(std::shared_ptr<const Filter>(registry.create(id)), params);
}

void Pipeline::addStep(std::string_view text, const FilterRegistry& registry) {
    const StepText step = parseStepText(text);
    add(step.id, step.params, registry);
}

void Pipeline::append(const Pipeline& other) {
    steps_.insert(steps_.end(), other.steps_.begin(), other.steps_.end());
}

Pipeline Pipeline::parse(std::string_view recipe, const FilterRegistry& registry) {
    if (recipe.substr(0, 3) == "\xEF\xBB\xBF") recipe.remove_prefix(3); // UTF-8 BOM (Not Defteri ekleyebilir)
    Pipeline pipeline;
    std::size_t lineNo = 0;
    while (!recipe.empty()) {
        ++lineNo;
        const std::size_t newline = recipe.find('\n');
        std::string_view line = recipe.substr(0, newline);
        recipe = (newline == std::string_view::npos) ? std::string_view{} : recipe.substr(newline + 1);
        if (const std::size_t hash = line.find('#'); hash != std::string_view::npos) line = line.substr(0, hash);
        while (!line.empty()) {
            const std::size_t semicolon = line.find(';');
            const std::string_view part = trim(line.substr(0, semicolon));
            line = (semicolon == std::string_view::npos) ? std::string_view{} : line.substr(semicolon + 1);
            if (part.empty()) continue;
            try {
                pipeline.addStep(part, registry);
            } catch (const std::invalid_argument& e) {
                throw std::invalid_argument("satır " + std::to_string(lineNo) + ": " + e.what());
            }
        }
    }
    return pipeline;
}

std::string Pipeline::toString() const {
    std::string s;
    for (const PipelineStep& step : steps_) s += step.toString() + "\n";
    return s;
}

PipelineResult Pipeline::run(const Image& src) const {
    requireNonEmpty(src, "Pipeline::run");
    PipelineResult result{src, {}};
    result.steps.reserve(steps_.size());
    for (const PipelineStep& step : steps_) {
        const auto start = std::chrono::steady_clock::now();
        FilterOutput out = step.filter->run(result.image, step.params);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        result.image = std::move(out.image);
        result.steps.push_back(StepReport{step.toString(), ms, std::move(out.message)});
    }
    return result;
}

} // namespace imglib
