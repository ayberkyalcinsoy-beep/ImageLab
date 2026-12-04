include(FetchContent)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(imglib_tests
    test_smoke.cpp
    test_image.cpp
    test_io.cpp
    test_point.cpp
    test_geometry.cpp
    test_filter.cpp
    test_neighborhood.cpp
    test_histogram.cpp
    test_parallel.cpp
    test_segmentation.cpp
    test_effects.cpp
)
target_link_libraries(imglib_tests PRIVATE imglib GTest::gtest_main imagelab_warnings)

include(GoogleTest)
gtest_discover_tests(imglib_tests DISCOVERY_MODE PRE_TEST)

# Komut satırı aracı: çıkış kodu ve çıktı kontrolleri
add_test(NAME cli.version COMMAND imglib-cli --version)
set_tests_properties(cli.version PROPERTIES PASS_REGULAR_EXPRESSION "^imglib [0-9]+\\.[0-9]+\\.[0-9]+")
add_test(NAME cli.unknown_option COMMAND imglib-cli --bilinmeyen)
set_tests_properties(cli.unknown_option PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli.missing_input COMMAND imglib-cli olmayan_dosya.png -o cikti.png)
set_tests_properties(cli.missing_input PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli.list COMMAND imglib-cli --list)
set_tests_properties(cli.list PROPERTIES PASS_REGULAR_EXPRESSION "brightness_contrast")
add_test(NAME cli.unknown_filter COMMAND imglib-cli girdi.png -f bilinmeyen_filtre -o cikti.png)
set_tests_properties(cli.unknown_filter PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli.bench COMMAND imglib-cli --bench -f "gaussian sigma=1" -f "median radius=2" --repeat 1)
set_tests_properties(cli.bench PROPERTIES PASS_REGULAR_EXPRESSION "median radius=2 border=0")
add_test(NAME cli.bad_threads COMMAND imglib-cli --bench --threads 999)
set_tests_properties(cli.bad_threads PROPERTIES WILL_FAIL TRUE)
# Hazır zincirler örnek görüntülerde (samples/, tools/gen_samples ile üretilir)
set(SAMPLES ${PROJECT_SOURCE_DIR}/samples)
add_test(NAME cli.count_coins
         COMMAND imglib-cli ${SAMPLES}/paralar.jpg -f count_objects -o ${CMAKE_CURRENT_BINARY_DIR}/paralar_sayim.png)
set_tests_properties(cli.count_coins PROPERTIES PASS_REGULAR_EXPRESSION "11 nesne bulundu")
add_test(NAME cli.count_shapes
         COMMAND imglib-cli ${SAMPLES}/geometrik.bmp -f count_objects -o ${CMAKE_CURRENT_BINARY_DIR}/sekil_sayim.png)
set_tests_properties(cli.count_shapes PROPERTIES PASS_REGULAR_EXPRESSION "8 nesne bulundu · Otsu eşiği [0-9]+ · koyu")
add_test(NAME cli.scan_document
         COMMAND imglib-cli ${SAMPLES}/belge.jpg -f document_scan --threads 2
                 -o ${CMAKE_CURRENT_BINARY_DIR}/belge_tarama.png)
set_tests_properties(cli.scan_document PROPERTIES PASS_REGULAR_EXPRESSION "1 kanal")
# Türkçe karakterli dosya adı komut satırından okunur; tek kanallı PGM de.
add_test(NAME cli.unicode_name
         COMMAND imglib-cli "${SAMPLES}/kış_manzarası.jpg" -f "median radius=2"
                 -o "${CMAKE_CURRENT_BINARY_DIR}/kış_medyan.png")
set_tests_properties(cli.unicode_name PROPERTIES PASS_REGULAR_EXPRESSION "1024×683, 3 kanal")
add_test(NAME cli.gray_pgm
         COMMAND imglib-cli ${SAMPLES}/ay_yuzeyi.pgm -f canny -o ${CMAKE_CURRENT_BINARY_DIR}/ay_canny.png)
set_tests_properties(cli.gray_pgm PROPERTIES PASS_REGULAR_EXPRESSION "512×512, 1 kanal")

# Arayüz testleri (Qt Test): pencere ekransız açılır ve kullanıcı gibi sürülür.
if(IMAGELAB_BUILD_GUI)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_executable(imagelab_gui_tests test_gui.cpp)
    set_target_properties(imagelab_gui_tests PROPERTIES AUTOMOC ON)
    target_link_libraries(imagelab_gui_tests PRIVATE imagelab_gui Qt6::Test imagelab_warnings)
    add_test(NAME gui COMMAND imagelab_gui_tests)
    set_tests_properties(gui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
