#include <filesystem>
#include <fstream>
#include <SDL3/SDL_filesystem.h>
#include "application/file_system.h"
#include <cstdint>
#include <vector>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("SDL searches sample files before packaged shared assets", "[application][file]")
{
    namespace fs     = std::filesystem;
    const char* base = SDL_GetBasePath();
    REQUIRE(base);
    spark::application::FileSystem files;
    REQUIRE(files.Init());
    const char*                        name   = "spark-test-search-order.tmp";
    const auto                         local  = fs::path(base) / name;
    const auto                         shared = fs::path(base) / "assets" / name;
    REQUIRE_FALSE(fs::exists(local));
    REQUIRE_FALSE(fs::exists(shared));
    fs::create_directories(shared.parent_path());
    std::ofstream(shared) << "b";
    std::ofstream(local) << "a";
    std::vector<uint8_t> bytes;
    CHECK(files.ReadFile(name, bytes));
    CHECK(bytes == std::vector<uint8_t>{'a'});
    fs::remove(local);
    CHECK(files.ReadFile(name, bytes));
    CHECK(bytes == std::vector<uint8_t>{'b'});
    fs::remove(shared);
    CHECK_FALSE(files.ReadFile(name, bytes));
    CHECK(bytes == std::vector<uint8_t>{'b'});
}
