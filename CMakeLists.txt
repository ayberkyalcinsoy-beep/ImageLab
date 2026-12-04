cmake_minimum_required(VERSION 3.25)

project(ImageLab
    VERSION 0.1.0
    DESCRIPTION "C++20 görüntü işleme kütüphanesi (imglib) ve Qt 6 masaüstü uygulaması"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Derleme tipi" FORCE)
endif()

option(IMAGELAB_BUILD_GUI   "Qt 6 masaüstü uygulamasını derle" ON)
option(IMAGELAB_BUILD_TESTS "Birim testlerini derle (GoogleTest indirilir)" ON)
option(IMAGELAB_BUILD_TOOLS "Yardımcı araçları derle (örnek görüntü üreticisi)" ON)

# Kaynak dosyalar UTF-8 (Türkçe metinler). GCC zaten UTF-8 okur, MSVC'ye söylemek gerekir.
if(MSVC)
    add_compile_options(/utf-8)
endif()

# Sadece kendi hedeflerimize uygulanan uyarı ayarları (üçüncü parti kod etkilenmez).
add_library(imagelab_warnings INTERFACE)
if(MSVC)
    target_compile_options(imagelab_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(imagelab_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_subdirectory(lib)
add_subdirectory(apps/cli)

if(IMAGELAB_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(IMAGELAB_BUILD_GUI)
    add_subdirectory(apps/gui)
endif()

if(IMAGELAB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
