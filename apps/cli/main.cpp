// imglib-cli — ImageLab komut satırı aracı.
//
//   imglib-cli <girdi> -o <çıktı> [-f "<adım>"]... [--recipe <dosya>]... [-q <1-100>]
//   imglib-cli --list                filtreler ve parametreleri
//   imglib-cli --info <girdi>        görüntü bilgisi
//   imglib-cli --version | --help
//
// Çıkış kodları: 0 başarılı, 1 çalışma hatası (dosya, biçim, filtre), 2 kullanım hatası.
#include <imglib/FilterRegistry.hpp>
#include <imglib/Pipeline.hpp>
#include <imglib/io.hpp>
#include <imglib/version.hpp>

#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

// Yanlış kullanım (çıkış kodu 2).
struct UsageError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Argümanları UTF-8 olarak döndürür. Windows'ta argv sistem kod sayfasındadır ve Türkçe
// karakterler (ı, ş, ğ, ...) bozulabilir; bu yüzden geniş karakterli komut satırı okunup çevrilir.
std::vector<std::string> utf8Arguments(int argc, char** argv) {
#ifdef _WIN32
    int count = 0;
    LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (wide != nullptr) {
        std::vector<std::string> args;
        args.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) {
            const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(bytes > 1 ? static_cast<std::size_t>(bytes - 1) : 0, '\0');
            if (bytes > 1) WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, s.data(), bytes, nullptr, nullptr);
            args.push_back(std::move(s));
        }
        LocalFree(wide);
        return args;
    }
#endif
    return std::vector<std::string>(argv, argv + argc);
}

void printUsage(std::FILE* out) {
    std::fprintf(out, "ImageLab komut satırı aracı (imglib %s)\n\n", imglib::version());
    std::fprintf(out,
                 "Kullanım:\n"
                 "  imglib-cli <girdi> -o <çıktı> [seçenekler]   görüntüyü işle ve / veya dönüştür\n"
                 "  imglib-cli --list                            filtreleri ve parametrelerini listele\n"
                 "  imglib-cli --info <girdi>                    boyut, kanal ve dosya bilgisi\n"
                 "  imglib-cli --version | --help\n\n"
                 "Seçenekler:\n"
                 "  -f, --filter \"<adım>\"   filtre adımı ekle; birden çok kez verilebilir, sırayla uygulanır\n"
                 "                          örnek: -f \"brightness_contrast brightness=20 contrast=1.2\"\n"
                 "  --recipe <dosya>        tarif dosyasındaki adımları ekle (her satır bir adım, '#' yorum)\n"
                 "  -q, --quality <1-100>   JPEG kalitesi (varsayılan 92)\n\n"
                 "Biçimler: .png .jpg .jpeg .bmp .ppm .pgm .pnm (çıktı biçimi uzantıdan seçilir)\n");
}

int parseInt(std::string_view text, const std::string& option) {
    int value = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end)
        throw UsageError(option + " için tam sayı bekleniyordu: " + std::string(text));
    return value;
}

enum class Mode { Help, Version, List, Info, Convert };

struct StepSource {
    bool fromFile;    // true: --recipe dosyası, false: -f adımı
    std::string text; // adım metni ya da dosya yolu (UTF-8)
};

struct Options {
    Mode mode = Mode::Convert;
    std::string input;
    std::string output;
    int quality = 92;
    std::vector<StepSource> steps; // verildikleri sırayla
};

Options parseArguments(const std::vector<std::string>& args) {
    if (args.size() <= 1) throw UsageError("argüman verilmedi");
    Options opt;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string& arg = args[i];
        const auto value = [&]() -> const std::string& {
            if (i + 1 >= args.size()) throw UsageError(arg + " bir değer bekliyor");
            return args[++i];
        };
        if (arg == "-h" || arg == "--help" || arg == "--version" || arg == "--list") {
            opt.mode = arg == "--version" ? Mode::Version : arg == "--list" ? Mode::List : Mode::Help;
            return opt;
        }
        if (arg == "--info") {
            opt.mode = Mode::Info;
            opt.input = value();
        } else if (arg == "-o" || arg == "--output") {
            opt.output = value();
        } else if (arg == "-f" || arg == "--filter") {
            opt.steps.push_back(StepSource{false, value()});
        } else if (arg == "--recipe") {
            opt.steps.push_back(StepSource{true, value()});
        } else if (arg == "-q" || arg == "--quality") {
            opt.quality = parseInt(value(), arg);
            if (opt.quality < 1 || opt.quality > 100) throw UsageError("-q 1 ile 100 arasında olmalı");
        } else if (arg.size() > 1 && arg[0] == '-') {
            throw UsageError("bilinmeyen seçenek: " + arg);
        } else if (opt.input.empty()) {
            opt.input = arg;
        } else {
            throw UsageError("fazladan argüman: " + arg);
        }
    }
    if (opt.input.empty()) throw UsageError("girdi dosyası verilmedi");
    if (opt.mode == Mode::Convert && opt.output.empty()) throw UsageError("çıktı dosyası verilmedi (-o)");
    return opt;
}

double millisecondsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

std::string humanSize(std::uintmax_t bytes) {
    char buf[32];
    if (bytes < 1024) {
        std::snprintf(buf, sizeof buf, "%llu B", static_cast<unsigned long long>(bytes));
    } else if (bytes < 1024 * 1024) {
        std::snprintf(buf, sizeof buf, "%.1f KB", static_cast<double>(bytes) / 1024.0);
    } else {
        std::snprintf(buf, sizeof buf, "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    }
    return buf;
}

const char* channelName(int channels) {
    switch (channels) {
    case 1: return "gri";
    case 2: return "gri + alfa";
    case 3: return "RGB";
    case 4: return "RGBA";
    default: return "?";
    }
}

std::string describeParam(const imglib::ParamSpec& s) {
    using imglib::formatNumber;
    std::string text;
    switch (s.kind) {
    case imglib::ParamKind::Real:
        text = "sayı " + formatNumber(s.min) + " … " + formatNumber(s.max);
        break;
    case imglib::ParamKind::Int:
        text = "tam sayı " + formatNumber(s.min) + " … " + formatNumber(s.max);
        break;
    case imglib::ParamKind::Bool:
        text = "0 / 1";
        break;
    case imglib::ParamKind::Choice:
        for (std::size_t i = 0; i < s.choices.size(); ++i)
            text += (i == 0 ? "" : ", ") + std::to_string(i) + " = " + s.choices[i];
        break;
    }
    return text + "  (varsayılan " + formatNumber(s.def) + ")  " + s.label;
}

int runList() {
    const imglib::FilterRegistry& registry = imglib::FilterRegistry::instance();
    std::printf("Filtreler (%llu)\n", static_cast<unsigned long long>(registry.size()));
    for (const std::string& category : registry.categories()) {
        std::printf("\n%s\n", category.c_str());
        for (const imglib::Filter* f : registry.list()) {
            if (f->category() != category) continue;
            std::printf("  %-22s %s\n", f->id().c_str(), f->name().c_str());
            for (const imglib::ParamSpec& s : f->params())
                std::printf("      %-12s %s\n", s.key.c_str(), describeParam(s).c_str());
        }
    }
    std::printf("\nÖrnek: imglib-cli foto.jpg -f \"gamma gamma=1.8\" -f grayscale -o sonuc.png\n");
    return 0;
}

int runInfo(const Options& opt) {
    const fs::path file = imglib::pathFromUtf8(opt.input);
    const auto start = Clock::now();
    const imglib::Image img = imglib::load(file);
    const double readMs = millisecondsSince(start);

    std::error_code ec;
    const std::uintmax_t fileBytes = fs::file_size(file, ec);
    std::printf("dosya    : %s (%s)\n", opt.input.c_str(), ec ? "boyut bilinmiyor" : humanSize(fileBytes).c_str());
    std::printf("boyut    : %d × %d piksel\n", img.width(), img.height());
    std::printf("kanal    : %d (%s)\n", img.channels(), channelName(img.channels()));

    // Kanal başına ortalama değer
    std::vector<double> sum(static_cast<std::size_t>(img.channels()), 0.0);
    for (int y = 0; y < img.height(); ++y) {
        const std::uint8_t* row = img.row(y);
        for (std::size_t i = 0; i < img.rowSize(); ++i) sum[i % sum.size()] += row[i];
    }
    std::printf("ortalama :");
    for (const double s : sum) std::printf(" %.1f", s / static_cast<double>(img.pixelCount()));
    std::printf("\nokuma    : %.1f ms\n", readMs);
    return 0;
}

std::string readTextFile(const std::string& utf8Path) {
    std::ifstream in(imglib::pathFromUtf8(utf8Path), std::ios::binary);
    if (!in) throw std::runtime_error("tarif dosyası açılamadı: " + utf8Path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// -f ve --recipe kaynaklarından zinciri kurar. Hatalar, görüntü okunmadan önce yakalanır.
imglib::Pipeline buildPipeline(const std::vector<StepSource>& sources) {
    imglib::Pipeline pipeline;
    for (const StepSource& source : sources) {
        try {
            if (source.fromFile)
                pipeline.append(imglib::Pipeline::parse(readTextFile(source.text)));
            else
                pipeline.addStep(source.text);
        } catch (const std::invalid_argument& e) {
            throw std::runtime_error((source.fromFile ? source.text + ", " : "-f \"" + source.text + "\": ") + e.what());
        }
    }
    return pipeline;
}

int runConvert(const Options& opt) {
    imglib::registerBuiltinFilters();
    const imglib::Pipeline pipeline = buildPipeline(opt.steps);
    const fs::path in = imglib::pathFromUtf8(opt.input);
    const fs::path out = imglib::pathFromUtf8(opt.output);
    (void)imglib::formatFromExtension(out); // desteklenmeyen uzantıda dosyayı okumadan dur

    auto start = Clock::now();
    const imglib::Image img = imglib::load(in);
    std::printf("%s  %d×%d, %d kanal  (okuma %.1f ms)\n", opt.input.c_str(), img.width(), img.height(), img.channels(),
                millisecondsSince(start));

    const imglib::PipelineResult result = pipeline.run(img);
    for (std::size_t i = 0; i < result.steps.size(); ++i) {
        const imglib::StepReport& step = result.steps[i];
        std::printf("  %llu. %-44s %8.1f ms%s%s\n", static_cast<unsigned long long>(i + 1), step.step.c_str(),
                    step.milliseconds, step.message.empty() ? "" : "  — ", step.message.c_str());
    }

    start = Clock::now();
    imglib::save(result.image, out, opt.quality);
    std::printf("→ %s  %d×%d, %d kanal  (yazma %.1f ms)\n", opt.output.c_str(), result.image.width(),
                result.image.height(), result.image.channels(), millisecondsSince(start));
    return 0;
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8); // Türkçe karakterler konsolda doğru görünsün
#endif
    try {
        const Options opt = parseArguments(utf8Arguments(argc, argv));
        switch (opt.mode) {
        case Mode::Help:
            printUsage(stdout);
            return 0;
        case Mode::Version:
            std::printf("imglib %s\n", imglib::version());
            return 0;
        case Mode::List:
            imglib::registerBuiltinFilters();
            return runList();
        case Mode::Info:
            return runInfo(opt);
        case Mode::Convert:
            return runConvert(opt);
        }
    } catch (const UsageError& e) {
        std::fprintf(stderr, "hata: %s\n\n", e.what());
        printUsage(stderr);
        return 2;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "hata: %s\n", e.what());
        return 1;
    }
    return 1;
}
