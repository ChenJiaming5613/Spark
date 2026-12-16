#pragma once

#include "utils/file.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

namespace spark::asset::test {

struct Files final : utils::IFileSystem
{
    std::unordered_map<std::string, std::vector<uint8_t>> bytes;

    bool ReadFile(const char* path, std::vector<uint8_t>& output) override
    {
        const auto found = bytes.find(path);
        if(found == bytes.end())
            return false;
        output = found->second;
        return true;
    }

    void Add(const char* path)
    {
        const auto    fullPath = std::filesystem::path(SPARK_ASSET_FIXTURE_DIR) / path;
        std::ifstream stream(fullPath, std::ios::binary);
        INFO("fixture " << fullPath.string());
        REQUIRE(stream);
        bytes[path].assign(std::istreambuf_iterator<char>(stream), {});
        REQUIRE_FALSE(bytes[path].empty());
    }

    void AddPair()
    {
        Add("models/pair.gltf");
        Add("models/tri.bin");
        Add("models/grid a.png");
    }
};

class ScopedFileSystem
{
public:
    explicit ScopedFileSystem(utils::IFileSystem* files)
        : m_previous(utils::GetFileSystem())
    {
        utils::SetFileSystem(files);
    }
    ~ScopedFileSystem() { utils::SetFileSystem(m_previous); }

    ScopedFileSystem(const ScopedFileSystem&)            = delete;
    ScopedFileSystem& operator=(const ScopedFileSystem&) = delete;

private:
    utils::IFileSystem* m_previous;
};

inline const std::vector<uint8_t> expectedPixels{
    255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 255, 255, 255, 255, 255, 0,
};

}  // namespace spark::asset::test
