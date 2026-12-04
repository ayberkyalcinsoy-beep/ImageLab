add_library(imglib STATIC
    src/version.cpp
    src/io/io.cpp
    src/io/pnm.cpp
    src/io/bmp.cpp
    src/io/stb.cpp
)
add_library(imglib::imglib ALIAS imglib)

target_include_directories(imglib
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
# stb yalnızca kütüphane içinde kullanılır. SYSTEM: onun uyarıları bizim derleme çıktımızı kirletmez.
target_include_directories(imglib SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/stb)
target_compile_features(imglib PUBLIC cxx_std_20)
target_compile_definitions(imglib PRIVATE IMGLIB_VERSION="${PROJECT_VERSION}")
target_link_libraries(imglib PRIVATE imagelab_warnings)
