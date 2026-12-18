#include "application/file_system.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("File search prefers local files, falls back to assets and preserves bytes on failure", "[application][file]")
{
    namespace fs = std::filesystem;
    spark::application::FileSystem files;
    REQUIRE(files.Init());
    constexpr char name[] = "spark-test-search-order.tmp";
    const auto     shared = fs::path("assets") / name;
    REQUIRE_FALSE(fs::exists(name));
    REQUIRE_FALSE(fs::exists(shared));
    fs::create_directories(shared.parent_path());
    std::ofstream(shared) << "b";
    std::ofstream(name) << "a";
    std::vector<uint8_t> bytes;
    REQUIRE(files.ReadFile(name, bytes));
    CHECK(bytes == std::vector<uint8_t>{'a'});
    std::ofstream(name).close();
    REQUIRE(files.ReadFile(name, bytes));
    CHECK(bytes.empty());
    fs::remove(name);
    REQUIRE(files.ReadFile(name, bytes));
    CHECK(bytes == std::vector<uint8_t>{'b'});
    fs::remove(shared);
    CHECK_FALSE(files.ReadFile(name, bytes));
    CHECK_FALSE(files.ReadFile("", bytes));
    CHECK(bytes == std::vector<uint8_t>{'b'});
}
