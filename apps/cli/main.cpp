// imglib-cli — ImageLab komut satırı aracı (Faz 0 iskeleti).
#include <imglib/version.hpp>

#include <cstdio>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8); // Türkçe karakterler konsolda doğru görünsün
#endif
    if (argc > 1 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("imglib %s\n", imglib::version());
        return 0;
    }
    std::printf("ImageLab komut satırı aracı (imglib %s)\n", imglib::version());
    std::printf("Kullanım: imglib-cli --version\n");
    return 0;
}
