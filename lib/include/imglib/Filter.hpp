#pragma once
// imglib — filtre arayüzü. Arayüz (GUI) ve komut satırı filtreleri bu tanımlardan otomatik gösterir:
// her ParamSpec için bir kaydırıcı / kutu üretilir, filtre Filter::run ile uygulanır.
//
// Desenler:
//  - Strategy: her filtre aynı arayüzü uygular, çağıran hangisi olduğunu bilmez.
//  - NVI (sanal olmayan arayüz): run() herkese açıktır ve sanal değildir; parametreleri doğrular,
//    sonra korumalı sanal process()'i çağırır. Doğrulama her filtrede tek bir yerde yapılır.

#include <imglib/Image.hpp>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace imglib {

enum class ParamKind {
    Real,  // ondalıklı sayı (kaydırıcı + ondalık kutu)
    Int,   // tam sayı
    Bool,  // 0 / 1 (onay kutusu)
    Choice // seçenek listesinden indeks (açılır liste)
};

struct ParamSpec {
    std::string key;   // "sigma": komut satırı ve tarif dosyalarındaki ad (küçük harf, rakam, '_')
    std::string label; // "Sigma (σ)": arayüzde görünen ad
    ParamKind kind = ParamKind::Real;
    double min = 0.0;
    double max = 1.0;
    double def = 0.0;                 // varsayılan
    double step = 0.1;                // arayüzde bir adım
    std::vector<std::string> choices; // yalnızca Choice: indeks → görünen ad

    // Arayüz düzeni ipucu (isteğe bağlı). Aynı ızgara adını taşıyan sayı parametreleri kaydırıcı yerine
    // tek bir tabloda, (satır, sütun) hücrelerinde küçük kutular olarak gösterilir: ör. 3×3 çekirdeğin
    // dokuz ağırlığı. Ad boşsa parametre normal satırdır. Komut satırı ve tarifler bundan etkilenmez.
    std::string grid;
    int row = 0;
    int column = 0;
    static constexpr int kMaxGridSide = 8;

    // Kopyasını ızgara hücresine yerleştirir: ParamSpec::real(...).inGrid("Ağırlıklar", 0, 2)
    [[nodiscard]] ParamSpec inGrid(std::string gridName, int gridRow, int gridColumn) const;

    [[nodiscard]] static ParamSpec real(std::string key, std::string label, double min, double max, double def,
                                        double step);
    [[nodiscard]] static ParamSpec integer(std::string key, std::string label, int min, int max, int def);
    [[nodiscard]] static ParamSpec boolean(std::string key, std::string label, bool def);
    [[nodiscard]] static ParamSpec choice(std::string key, std::string label, std::vector<std::string> choices,
                                          int def = 0);
};

// Parametre değerleri: anahtar → değer. Int / Bool / Choice da double olarak tutulur.
// std::less<> sayesinde std::string_view ile de aranabilir.
using Params = std::map<std::string, double, std::less<>>;

struct FilterInfo {
    std::string id;          // "gaussian": komut satırı / tarif dosyası (küçük harf, rakam, '_')
    std::string name;        // "Gauss Bulanıklaştırma": arayüz
    std::string category;    // "Bulanıklaştırma": arayüzdeki ağaç
    std::string description; // kısa açıklama (ipucu metni)
    std::vector<ParamSpec> params;
};

struct FilterOutput {
    Image image;
    std::string message; // isteğe bağlı bilgi: "Otsu eşiği: 117", "12 nesne bulundu"
};

class Filter {
public:
    // Tanım hatalıysa (geçersiz kimlik, aralık dışı varsayılan, ...) std::invalid_argument.
    explicit Filter(FilterInfo info);
    virtual ~Filter() = default;

    // Çok biçimli taban sınıf: dilimlenmeyi (slicing) önlemek için kopyalama kapalı.
    Filter(const Filter&) = delete;
    Filter& operator=(const Filter&) = delete;

    [[nodiscard]] const FilterInfo& info() const noexcept { return info_; }
    [[nodiscard]] const std::string& id() const noexcept { return info_.id; }
    [[nodiscard]] const std::string& name() const noexcept { return info_.name; }
    [[nodiscard]] const std::string& category() const noexcept { return info_.category; }
    [[nodiscard]] const std::string& description() const noexcept { return info_.description; }
    [[nodiscard]] const std::vector<ParamSpec>& params() const noexcept { return info_.params; }
    [[nodiscard]] const ParamSpec* findParam(std::string_view key) const noexcept;

    // Tüm parametreler varsayılan değerleriyle.
    [[nodiscard]] Params defaults() const;

    // Eksikleri varsayılanla tamamlar ve doğrular. Bilinmeyen anahtar, aralık dışı değer ya da
    // tam sayı beklenen yerde kesirli değer → std::invalid_argument (mesajda filtre ve parametre adı).
    [[nodiscard]] Params resolve(const Params& given) const;

    // Parametreleri çözer ve filtreyi uygular. Girdi değişmez; sonuç yeni bir görüntüdür.
    [[nodiscard]] FilterOutput run(const Image& src, const Params& params = {}) const;
    [[nodiscard]] Image apply(const Image& src, const Params& params = {}) const { return run(src, params).image; }

protected:
    // Asıl iş. params her zaman resolve()'dan geçmiş (tam ve geçerli) gelir.
    [[nodiscard]] virtual FilterOutput process(const Image& src, const Params& params) const = 0;

private:
    FilterInfo info_;
};

// Tanım + işlevden (lambda) filtre. Yerleşik filtrelerin çoğu böyle tanımlanır.
class FunctionFilter final : public Filter {
public:
    using Function = std::function<FilterOutput(const Image&, const Params&)>;
    FunctionFilter(FilterInfo info, Function fn);

protected:
    [[nodiscard]] FilterOutput process(const Image& src, const Params& params) const override;

private:
    Function fn_;
};

// Çözülmüş parametrelerden okuma (anahtar yoksa std::out_of_range).
[[nodiscard]] double paramReal(const Params& params, std::string_view key);
[[nodiscard]] int paramInt(const Params& params, std::string_view key);
[[nodiscard]] bool paramBool(const Params& params, std::string_view key);

// Yerel ayardan bağımsız sayı ↔ metin: ondalık ayırıcı her zaman '.' (Türkçe Windows'ta bile).
[[nodiscard]] std::string formatNumber(double value);
[[nodiscard]] std::optional<double> parseNumber(std::string_view text) noexcept;

} // namespace imglib
