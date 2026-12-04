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

# Arayüz testleri (Qt Test): pencere ekransız açılır ve kullanıcı gibi sürülür.
if(IMAGELAB_BUILD_GUI)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_executable(imagelab_gui_tests test_gui.cpp)
    set_target_properties(imagelab_gui_tests PROPERTIES AUTOMOC ON)
    target_link_libraries(imagelab_gui_tests PRIVATE imagelab_gui Qt6::Test imagelab_warnings)
    add_test(NAME gui COMMAND imagelab_gui_tests)
    set_tests_properties(gui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
