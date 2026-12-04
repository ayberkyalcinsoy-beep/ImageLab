#include <gtest/gtest.h>

#include <imglib/version.hpp>

#include <string>

TEST(Smoke, VersionIsNotEmpty) {
    EXPECT_FALSE(std::string(imglib::version()).empty());
}
