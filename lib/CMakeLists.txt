add_library(imglib STATIC
    src/version.cpp
    src/memory.cpp
    src/image.cpp
    src/parallel.cpp
    src/io/io.cpp
    src/io/pnm.cpp
    src/io/bmp.cpp
    src/io/stb.cpp
    src/ops/point.cpp
    src/ops/geometry.cpp
    src/ops/neighborhood.cpp
    src/ops/histogram.cpp
    src/ops/segmentation.cpp
    src/ops/effects.cpp
    src/ops/hough.cpp
    src/Kernel.cpp
    src/Filter.cpp
    src/FilterRegistry.cpp
    src/Pipeline.cpp
    src/builtin_filters.cpp
)
add_library(imglib::imglib ALIAS imglib)

find_package(Threads REQUIRED)

target_include_directories(imglib
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
# stb yalnızca kütüphane içinde kullanılır. SYSTEM: onun uyarıları bizim derleme çıktımızı kirletmez.
target_include_directories(imglib SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/stb)
target_compile_features(imglib PUBLIC cxx_std_20)
target_compile_definitions(imglib PRIVATE IMGLIB_VERSION="${PROJECT_VERSION}")
target_link_libraries(imglib
    PUBLIC  Threads::Threads
    PRIVATE imagelab_warnings)
