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
)
target_link_libraries(imglib_tests PRIVATE imglib GTest::gtest_main imagelab_warnings)

include(GoogleTest)
gtest_discover_tests(imglib_tests DISCOVERY_MODE PRE_TEST)
