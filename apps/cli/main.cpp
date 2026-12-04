// imglib-cli — ImageLab komut satırı aracı.
//
//   imglib-cli <girdi> -o <çıktı> [-q <1-100>]   biçim dönüştür
//   imglib-cli --info <girdi>                    görüntü bilgisi
//   imglib-cli --version | --help
//
// Çıkış kodları: 0 başarılı, 1 çalışma hatası (dosya, biçim), 2 kullanım hatası.
#include <imglib/io.hpp>
#include <imglib/version.hpp>

#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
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
                 "  imglib-cli <girdi> -o <çıktı> [-q <1-100>]   biçim dönüştür (-q: JPEG kalitesi, varsayılan 92)\n"
                 "  imglib-cli --info <girdi>                    boyut, kanal ve dosya bilgisi\n"
                 "  imglib-cli --version | --help\n\n"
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

enum class Mode { Help, Version, Info, Convert };

struct Options {
    Mode mode = Mode::Convert;
    std::string input;
    std::string output;
    int quality = 92;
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
        if (arg == "-h" || arg == "--help") {
            opt.mode = Mode::Help;
            return opt;
        }
        if (arg == "--version") {
            opt.mode = Mode::Version;
            return opt;
        }
        if (arg == "--info") {
            opt.mode = Mode::Info;
            opt.input = value();
        } else if (arg == "-o" || arg == "--output") {
            opt.output = value();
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

    // Kanal başına ortalama parlaklık
    std::vector<double> sum(static_cast<std::size_t>(img.channels()), 0.0);
    for (int y = 0; y < img.height(); ++y) {
        const std::uint8_t* row = img.row(y);
        for (std::size_t i = 0; i < img.rowSize(); ++i) sum[i % sum.size()] += row[i];
    }
    std::printf("ortalama :");
    for (double s : sum) std::printf(" %.1f", s / static_cast<double>(img.pixelCount()));
    std::printf("\nokuma    : %.1f ms\n", readMs);
    return 0;
}

int runConvert(const Options& opt) {
    const fs::path in = imglib::pathFromUtf8(opt.input);
    const fs::path out = imglib::pathFromUtf8(opt.output);
    (void)imglib::formatFromExtension(out); // desteklenmeyen uzantıda dosyayı okumadan dur

    auto start = Clock::now();
    const imglib::Image img = imglib::load(in);
    const double readMs = millisecondsSince(start);

    start = Clock::now();
    imglib::save(img, out, opt.quality);
    const double writeMs = millisecondsSince(start);

    std::printf("%s → %s  (%d×%d, %d kanal)  okuma %.1f ms, yazma %.1f ms\n", opt.input.c_str(), opt.output.c_str(),
                img.width(), img.height(), img.channels(), readMs, writeMs);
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
