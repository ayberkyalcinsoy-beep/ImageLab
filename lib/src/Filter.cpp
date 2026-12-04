// Filter: tanım doğrulama, parametre çözme ve NVI çağrısı.
#include <imglib/Filter.hpp>

#include <charconv>
#include <cmath>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace imglib {
namespace {

bool isIdentifier(std::string_view s) noexcept {
    if (s.empty()) return false;
    for (const char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}

[[noreturn]] void fail(const std::string& where, const std::string& what) {
    throw std::invalid_argument(where + ": " + what);
}

std::string rangeText(const ParamSpec& s) {
    return formatNumber(s.min) + " … " + formatNumber(s.max);
}

double lookup(const Params& params, std::string_view key) {
    const auto it = params.find(key);
    if (it == params.end()) throw std::out_of_range("parametre yok: " + std::string(key));
    return it->second;
}

} // namespace

// ---------------------------------------------------------------- ParamSpec

ParamSpec ParamSpec::real(std::string key, std::string label, double min, double max, double def, double step) {
    ParamSpec s;
    s.key = std::move(key);
    s.label = std::move(label);
    s.kind = ParamKind::Real;
    s.min = min;
    s.max = max;
    s.def = def;
    s.step = step;
    return s;
}

ParamSpec ParamSpec::integer(std::string key, std::string label, int min, int max, int def) {
    ParamSpec s = real(std::move(key), std::move(label), min, max, def, 1.0);
    s.kind = ParamKind::Int;
    return s;
}

ParamSpec ParamSpec::boolean(std::string key, std::string label, bool def) {
    ParamSpec s = real(std::move(key), std::move(label), 0.0, 1.0, def ? 1.0 : 0.0, 1.0);
    s.kind = ParamKind::Bool;
    return s;
}

ParamSpec ParamSpec::choice(std::string key, std::string label, std::vector<std::string> choices, int def) {
    ParamSpec s = real(std::move(key), std::move(label), 0.0, static_cast<double>(choices.size()) - 1.0, def, 1.0);
    s.kind = ParamKind::Choice;
    s.choices = std::move(choices);
    return s;
}

ParamSpec ParamSpec::inGrid(std::string gridName, int gridRow, int gridColumn) const {
    ParamSpec s = *this;
    s.grid = std::move(gridName);
    s.row = gridRow;
    s.column = gridColumn;
    return s;
}

// ---------------------------------------------------------------- Filter

Filter::Filter(FilterInfo info) : info_(std::move(info)) {
    if (!isIdentifier(info_.id)) fail("Filter", "geçersiz kimlik '" + info_.id + "' (küçük harf, rakam ve '_')");
    if (info_.name.empty()) fail(info_.id, "görünen ad boş");
    for (std::size_t i = 0; i < info_.params.size(); ++i) {
        const ParamSpec& s = info_.params[i];
        if (!isIdentifier(s.key)) fail(info_.id, "geçersiz parametre adı '" + s.key + "'");
        for (std::size_t j = 0; j < i; ++j)
            if (info_.params[j].key == s.key) fail(info_.id, "'" + s.key + "' iki kez tanımlanmış");
        if (!(s.min <= s.def && s.def <= s.max)) fail(info_.id, "'" + s.key + "' varsayılanı aralık dışında");
        if (!(s.step > 0.0)) fail(info_.id, "'" + s.key + "' adımı pozitif olmalı");
        if (s.kind == ParamKind::Choice &&
            (s.choices.empty() || s.min != 0.0 || s.max != static_cast<double>(s.choices.size()) - 1.0))
            fail(info_.id, "'" + s.key + "' seçenek listesi hatalı");
        if (!s.grid.empty()) {
            if (s.kind != ParamKind::Real && s.kind != ParamKind::Int)
                fail(info_.id, "'" + s.key + "' ızgarada yalnızca sayı parametresi olabilir");
            if (s.row < 0 || s.column < 0 || s.row >= ParamSpec::kMaxGridSide || s.column >= ParamSpec::kMaxGridSide)
                fail(info_.id, "'" + s.key + "' ızgara hücresi 0–" + std::to_string(ParamSpec::kMaxGridSide - 1) +
                                   " aralığında olmalı");
            for (std::size_t j = 0; j < i; ++j) {
                const ParamSpec& o = info_.params[j];
                if (o.grid == s.grid && o.row == s.row && o.column == s.column)
                    fail(info_.id, "'" + o.key + "' ile '" + s.key + "' aynı ızgara hücresinde");
            }
        }
    }
}

const ParamSpec* Filter::findParam(std::string_view key) const noexcept {
    for (const ParamSpec& s : info_.params)
        if (s.key == key) return &s;
    return nullptr;
}

Params Filter::defaults() const {
    Params out;
    for (const ParamSpec& s : info_.params) out.emplace(s.key, s.def);
    return out;
}

Params Filter::resolve(const Params& given) const {
    for (const auto& [key, value] : given) {
        if (findParam(key) != nullptr) continue;
        std::string known;
        for (const ParamSpec& s : info_.params) known += (known.empty() ? "" : ", ") + s.key;
        fail(info_.id, "bilinmeyen parametre '" + key + "'" +
                           (known.empty() ? std::string(" (bu filtrenin parametresi yok)") : " (geçerli: " + known + ")"));
    }
    Params out;
    for (const ParamSpec& s : info_.params) {
        const auto it = given.find(s.key);
        const double v = (it == given.end()) ? s.def : it->second;
        if (!std::isfinite(v)) fail(info_.id, "'" + s.key + "' geçerli bir sayı değil");
        if (v < s.min || v > s.max)
            fail(info_.id, "'" + s.key + "' = " + formatNumber(v) + " aralık dışında (" + rangeText(s) + ")");
        if (s.kind != ParamKind::Real && v != std::trunc(v))
            fail(info_.id, "'" + s.key + "' tam sayı olmalı (verilen " + formatNumber(v) + ")");
        out.emplace(s.key, v);
    }
    return out;
}

FilterOutput Filter::run(const Image& src, const Params& params) const {
    if (src.empty()) fail(info_.id, "boş görüntü");
    FilterOutput out = process(src, resolve(params));
    if (out.image.empty()) fail(info_.id, "filtre boş görüntü üretti");
    return out;
}

// ---------------------------------------------------------------- FunctionFilter

FunctionFilter::FunctionFilter(FilterInfo info, Function fn) : Filter(std::move(info)), fn_(std::move(fn)) {
    if (!fn_) fail(id(), "işlev boş");
}

FilterOutput FunctionFilter::process(const Image& src, const Params& params) const {
    return fn_(src, params);
}

// ---------------------------------------------------------------- yardımcılar

double paramReal(const Params& params, std::string_view key) {
    return lookup(params, key);
}

int paramInt(const Params& params, std::string_view key) {
    return static_cast<int>(std::lround(lookup(params, key)));
}

bool paramBool(const Params& params, std::string_view key) {
    return lookup(params, key) != 0.0;
}

std::string formatNumber(double value) {
    if (value == 0.0) value = 0.0; // −0 → 0
    char buf[64];
    // En kısa, geri okunabilir gösterim; ama tam sayılar bilimsel gösterime kaçmasın (100000, 1e+05 değil).
    const bool integral = std::abs(value) < 1e15 && value == std::trunc(value);
    const auto [end, ec] = integral ? std::to_chars(buf, buf + sizeof buf, value, std::chars_format::fixed, 0)
                                    : std::to_chars(buf, buf + sizeof buf, value);
    if (ec != std::errc{}) return "?";
    return std::string(buf, end);
}

std::optional<double> parseNumber(std::string_view text) noexcept {
    if (!text.empty() && text.front() == '+') text.remove_prefix(1);
    if (text.empty()) return std::nullopt;
    double value = 0.0;
    const char* last = text.data() + text.size();
    const auto [end, ec] = std::from_chars(text.data(), last, value);
    if (ec != std::errc{} || end != last || !std::isfinite(value)) return std::nullopt;
    return value;
}

} // namespace imglib
