// Filtre API'si: parametre doğrulama, kayıt defteri, zincir ve tarif metni.
#include <imglib/Filter.hpp>
#include <imglib/FilterRegistry.hpp>
#include <imglib/Pipeline.hpp>
#include <imglib/ops/geometry.hpp>
#include <imglib/ops/point.hpp>

#include "test_util.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

using namespace imglib;

namespace {

const FilterRegistry& builtins() {
    registerBuiltinFilters();
    return FilterRegistry::instance();
}

// Test filtresi: her kanala 'amount' ekler.
class AddFilter final : public Filter {
public:
    AddFilter()
        : Filter({"add", "Ekle", "Test", "Her kanala sabit ekler.",
                  {ParamSpec::integer("amount", "Miktar", -10, 10, 1), ParamSpec::choice("mode", "Mod", {"a", "b"}, 0)}}) {}

protected:
    FilterOutput process(const Image& src, const Params& p) const override {
        Image out = src;
        for (auto& v : out) v = clampByte(v + paramInt(p, "amount"));
        return {std::move(out), "eklendi"};
    }
};

} // namespace

// ---------------------------------------------------------------- Filter

TEST(Filter, ResolveFillsDefaultsAndValidates) {
    const AddFilter f;
    const Params p = f.resolve({});
    EXPECT_EQ(p.at("amount"), 1);
    EXPECT_EQ(p.at("mode"), 0);
    EXPECT_EQ(f.resolve({{"amount", -3}}).at("amount"), -3);
    EXPECT_THROW((void)f.resolve({{"amont", 1}}), std::invalid_argument);   // yazım hatası
    EXPECT_THROW((void)f.resolve({{"amount", 11}}), std::invalid_argument); // aralık dışı
    EXPECT_THROW((void)f.resolve({{"amount", 1.5}}), std::invalid_argument); // tam sayı değil
    EXPECT_THROW((void)f.resolve({{"mode", 2}}), std::invalid_argument);    // böyle seçenek yok
    EXPECT_THROW((void)f.resolve({{"amount", std::nan("")}}), std::invalid_argument);
}

TEST(Filter, ErrorMessageNamesFilterParameterAndRange) {
    const AddFilter f;
    try {
        (void)f.resolve({{"amount", 99}});
        FAIL() << "std::invalid_argument bekleniyordu";
    } catch (const std::invalid_argument& e) {
        const std::string msg = e.what();
        EXPECT_NE(msg.find("add"), std::string::npos) << msg;
        EXPECT_NE(msg.find("amount"), std::string::npos) << msg;
        EXPECT_NE(msg.find("-10"), std::string::npos) << msg;
    }
}

TEST(Filter, RunCallsProcessWithResolvedParams) {
    const AddFilter f;
    const FilterOutput out = f.run(Image(2, 2, 1, 5), {{"amount", 3}});
    EXPECT_EQ(out.image.at(1, 1), 8);
    EXPECT_EQ(out.message, "eklendi");
    EXPECT_EQ(f.apply(Image(1, 1, 1, 5)).at(0, 0), 6); // varsayılan amount = 1
    EXPECT_THROW((void)f.run(Image{}), std::invalid_argument);
}

TEST(Filter, InvalidDefinitionsAreRejected) {
    const auto same = [](const Image& src, const Params&) { return FilterOutput{src, {}}; };
    const auto make = [&](FilterInfo info) { return std::make_unique<FunctionFilter>(std::move(info), same); };
    EXPECT_NO_THROW((void)make({"ok", "Tamam", "Test", "", {}}));
    EXPECT_THROW((void)make({"Kotu Ad", "x", "Test", "", {}}), std::invalid_argument);
    EXPECT_THROW((void)make({"ok", "", "Test", "", {}}), std::invalid_argument);
    EXPECT_THROW((void)make({"ok", "x", "Test", "", {ParamSpec::integer("k", "K", 0, 5, 9)}}), std::invalid_argument);
    EXPECT_THROW((void)make({"ok", "x", "Test", "", {ParamSpec::choice("k", "K", {}, 0)}}), std::invalid_argument);
    EXPECT_THROW(
        (void)make({"ok", "x", "Test", "", {ParamSpec::real("k", "K", 0, 1, 0.5, 0.1), ParamSpec::real("k", "K", 0, 1, 0.5, 0.1)}}),
        std::invalid_argument);
    EXPECT_THROW((void)FunctionFilter({"ok", "x", "Test", "", {}}, nullptr), std::invalid_argument);
}

TEST(Filter, GridHintsAreValidated) {
    const auto same = [](const Image& src, const Params&) { return FilterOutput{src, {}}; };
    const auto make = [&](std::vector<ParamSpec> params) {
        return std::make_unique<FunctionFilter>(FilterInfo{"ok", "Tamam", "Test", "", std::move(params)}, same);
    };
    const auto cell = [](const char* key, int row, int column) {
        return ParamSpec::real(key, key, 0, 1, 0, 0.1).inGrid("g", row, column);
    };
    EXPECT_NO_THROW((void)make({cell("a", 0, 0), cell("b", 0, 1), cell("c", 1, 0)}));
    EXPECT_NO_THROW((void)make({cell("a", 0, 0), ParamSpec::real("b", "B", 0, 1, 0, 0.1).inGrid("h", 0, 0)})); // başka ızgara
    EXPECT_THROW((void)make({cell("a", 0, 0), cell("b", 0, 0)}), std::invalid_argument);           // aynı hücre
    EXPECT_THROW((void)make({cell("a", -1, 0)}), std::invalid_argument);                           // negatif
    EXPECT_THROW((void)make({cell("a", 0, ParamSpec::kMaxGridSide)}), std::invalid_argument);     // sınır dışı
    EXPECT_THROW((void)make({ParamSpec::boolean("a", "A", false).inGrid("g", 0, 0)}), std::invalid_argument); // sayı değil

    const ParamSpec original = ParamSpec::real("k", "K", 0, 1, 0, 0.1);
    const ParamSpec placed = original.inGrid("g", 2, 1);
    EXPECT_TRUE(original.grid.empty()); // kopyası değişir, kendisi değil
    EXPECT_EQ(placed.grid, "g");
    EXPECT_EQ(placed.row, 2);
    EXPECT_EQ(placed.column, 1);
    const Filter& kernel = builtins().get("kernel3x3");
    EXPECT_EQ(kernel.findParam("k12")->row, 1);
    EXPECT_EQ(kernel.findParam("k12")->column, 2);
}

// ---------------------------------------------------------------- FilterRegistry

TEST(Registry, AddFindCreate) {
    FilterRegistry r;
    r.add<AddFilter>();
    EXPECT_THROW(r.add<AddFilter>(), std::invalid_argument); // aynı kimlik
    EXPECT_EQ(r.size(), 1u);
    EXPECT_NE(r.find("add"), nullptr);
    EXPECT_EQ(r.find("yok"), nullptr);
    EXPECT_EQ(r.get("add").name(), "Ekle");
    EXPECT_THROW((void)r.get("yok"), std::invalid_argument);
    EXPECT_NE(r.create("add"), nullptr);
    EXPECT_THROW((void)r.create("yok"), std::invalid_argument);
}

TEST(Registry, BuiltinsAreRegisteredOnce) {
    const FilterRegistry& r = builtins();
    const std::size_t n = r.size();
    registerBuiltinFilters();
    EXPECT_EQ(r.size(), n);
    for (const char* id :
         {"document_scan", "count_objects", "grayscale", "invert", "brightness_contrast", "gamma", "hsv", "threshold",
          "sepia", "posterize", "flip", "rotate", "rotate_free", "crop", "scale", "resize", "box_blur", "gaussian",
          "median", "bilateral", "sharpen", "unsharp", "sobel", "prewitt", "canny", "laplacian", "emboss", "hough",
          "equalize", "auto_contrast", "otsu", "adaptive_threshold", "morphology", "components", "noise", "dither",
          "pixelate", "vignette", "kernel3x3"})
        EXPECT_NE(r.find(id), nullptr) << id;
    EXPECT_EQ(r.size(), 39u);
    const auto categories = r.categories();
    ASSERT_EQ(categories.size(), 10u);
    EXPECT_EQ(categories[0], "Hazır zincirler"); // demoda ilk görünen
    EXPECT_EQ(categories[1], "Renk");
    EXPECT_EQ(categories[2], "Geometri");
    EXPECT_EQ(categories.back(), "Konvolüsyon");
}

TEST(Registry, EveryBuiltinRunsWithDefaults) {
    for (const Image& img : {test::pattern(40, 30, 3), test::pattern(17, 9, 1)}) {
        for (const Filter* f : builtins().list()) {
            const FilterOutput out = f->run(img);
            EXPECT_FALSE(out.image.empty()) << f->id();
        }
    }
}

// ---------------------------------------------------------------- Pipeline

TEST(Pipeline, ParseStepText) {
    const StepText s = parseStepText("  brightness_contrast   brightness=-20 contrast=1.5 ");
    EXPECT_EQ(s.id, "brightness_contrast");
    EXPECT_EQ(s.params.at("brightness"), -20);
    EXPECT_EQ(s.params.at("contrast"), 1.5);
    EXPECT_EQ(parseStepText("x flag=true").params.at("flag"), 1);
    EXPECT_THROW((void)parseStepText(""), std::invalid_argument);
    EXPECT_THROW((void)parseStepText("x sigma"), std::invalid_argument);
    EXPECT_THROW((void)parseStepText("x sigma=abc"), std::invalid_argument);
    EXPECT_THROW((void)parseStepText("x sigma=1,5"), std::invalid_argument); // ondalık ayırıcı nokta olmalı
    EXPECT_THROW((void)parseStepText("x a=1 a=2"), std::invalid_argument);
}

TEST(Pipeline, RecipeRoundTrip) {
    const Pipeline p = Pipeline::parse("\xEF\xBB\xBF# başlık yorumu\n"
                                       "grayscale\n"
                                       "\n"
                                       "brightness_contrast brightness=10 contrast=1.5   # satır sonu yorumu\r\n"
                                       "flip direction=1; gamma gamma=2\n",
                                       builtins());
    ASSERT_EQ(p.size(), 4u);
    EXPECT_EQ(p.steps()[1].toString(), "brightness_contrast brightness=10 contrast=1.5");
    EXPECT_EQ(p.steps()[3].toString(), "gamma gamma=2");
    EXPECT_EQ(Pipeline::parse(p.toString(), builtins()).toString(), p.toString());
}

TEST(Pipeline, ErrorsReportLineNumbers) {
    try {
        (void)Pipeline::parse("grayscale\n\nbilinmeyen_filtre\n", builtins());
        FAIL() << "std::invalid_argument bekleniyordu";
    } catch (const std::invalid_argument& e) {
        EXPECT_NE(std::string(e.what()).find("satır 3"), std::string::npos) << e.what();
    }
    EXPECT_THROW((void)Pipeline::parse("gamma gamma=50", builtins()), std::invalid_argument); // aralık dışı
}

TEST(Pipeline, RunMatchesManualChain) {
    (void)builtins();
    const Image img = test::pattern(20, 10, 3);
    Pipeline p;
    p.add("grayscale");
    p.add("invert");
    p.addStep("rotate angle=0");
    const PipelineResult r = p.run(img);
    EXPECT_EQ(r.image, ops::rotate90(ops::invert(ops::grayscale(img)), 1));
    ASSERT_EQ(r.steps.size(), 3u);
    EXPECT_EQ(r.steps[2].step, "rotate angle=0");
    EXPECT_GE(r.steps[0].milliseconds, 0.0);
}

TEST(Pipeline, EmptyPipelineReturnsCopy) {
    const Image img = test::pattern(4, 4, 1);
    EXPECT_EQ(Pipeline{}.run(img).image, img);
    EXPECT_THROW((void)Pipeline{}.run(Image{}), std::invalid_argument);
}

// ---------------------------------------------------------------- sayı ↔ metin

TEST(Numbers, FormatAndParseAreLocaleIndependent) {
    EXPECT_EQ(formatNumber(2.0), "2");
    EXPECT_EQ(formatNumber(0.1), "0.1");
    EXPECT_EQ(formatNumber(-1.25), "-1.25");
    EXPECT_EQ(formatNumber(-0.0), "0");
    EXPECT_EQ(formatNumber(100000.0), "100000"); // tam sayı bilimsel gösterime kaçmaz
    EXPECT_EQ(formatNumber(-2000000.0), "-2000000");
    EXPECT_EQ(formatNumber(0.00001), "1e-05");    // küçük kesir yine en kısa biçimde, geri okunabilir
    EXPECT_EQ(parseNumber(formatNumber(0.00001)), 0.00001);
    EXPECT_EQ(parseNumber("1.5"), 1.5);
    EXPECT_EQ(parseNumber("+3"), 3.0);
    EXPECT_EQ(parseNumber("-2e2"), -200.0);
    EXPECT_FALSE(parseNumber("1,5").has_value());
    EXPECT_FALSE(parseNumber("abc").has_value());
    EXPECT_FALSE(parseNumber("").has_value());
    EXPECT_FALSE(parseNumber("inf").has_value());
}
