#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "utils/file.h"

namespace {

using spark::utils::IFileSystem;

class MemoryFileSystem final : public IFileSystem
{
public:
    explicit MemoryFileSystem(std::vector<uint8_t> data, bool succeed = true)
        : m_data(std::move(data))
        , m_succeed(succeed)
    {
    }

    bool ReadFile(const char* path, std::vector<uint8_t>& outBytes) override
    {
        m_lastPath = path;
        if(!m_succeed)
            return false;
        outBytes = m_data;
        return true;
    }

    std::string m_lastPath;

private:
    std::vector<uint8_t> m_data;
    bool                 m_succeed;
};

}  // namespace

TEST_CASE("ReadFile fails when no backend is registered", "[utils][file]")
{
    spark::utils::SetFileSystem(nullptr);

    std::vector<uint8_t> bytes{1};
    CHECK_FALSE(spark::utils::ReadFile("missing.bin", bytes));
}

TEST_CASE("ReadFile forwards to the injected backend", "[utils][file]")
{
    const std::vector<uint8_t> expected{0x03, 0x02, 0x01, 0x00};
    MemoryFileSystem           fileSystem(expected);
    spark::utils::SetFileSystem(&fileSystem);

    std::vector<uint8_t> bytes;
    REQUIRE(spark::utils::ReadFile("shaders/triangle_VSMain.vert.spv", bytes));
    CHECK(bytes == expected);
    CHECK(fileSystem.m_lastPath == "shaders/triangle_VSMain.vert.spv");

    spark::utils::SetFileSystem(nullptr);
}

TEST_CASE("ReadFile words converts aligned binary data", "[utils][file]")
{
    const std::vector<uint8_t> data{0x03, 0x02, 0x01, 0x00, 0x78, 0x56, 0x34, 0x12};
    MemoryFileSystem           fileSystem(data);
    spark::utils::SetFileSystem(&fileSystem);

    std::vector<uint32_t> words;
    REQUIRE(spark::utils::ReadFile("shaders/triangle_PSMain.frag.spv", words));
    REQUIRE(words.size() == 2);
    CHECK(words[0] == 0x00010203U);
    CHECK(words[1] == 0x12345678U);

    spark::utils::SetFileSystem(nullptr);
}

TEST_CASE("ReadFile words rejects unaligned binary data", "[utils][file]")
{
    const std::vector<uint8_t> data{0x01, 0x02, 0x03};
    MemoryFileSystem           fileSystem(data);
    spark::utils::SetFileSystem(&fileSystem);

    std::vector<uint32_t> words{0xdeadbeefU};
    CHECK_FALSE(spark::utils::ReadFile("bad.bin", words));
    CHECK(words == std::vector<uint32_t>{0xdeadbeefU});

    spark::utils::SetFileSystem(nullptr);
}

TEST_CASE("ReadFile propagates backend failures", "[utils][file]")
{
    MemoryFileSystem fileSystem({}, false);
    spark::utils::SetFileSystem(&fileSystem);

    std::vector<uint8_t> bytes{1};
    CHECK_FALSE(spark::utils::ReadFile("unreadable.bin", bytes));

    spark::utils::SetFileSystem(nullptr);
}
