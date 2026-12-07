#include "file.h"

#include <cstring>
#include <utility>

#include "utils/log.h"

namespace spark::utils {

namespace {

IFileSystem* g_fileSystem = nullptr;

}  // namespace

void SetFileSystem(IFileSystem* fileSystem)
{
    g_fileSystem = fileSystem;
}

IFileSystem* GetFileSystem()
{
    return g_fileSystem;
}

bool ReadFile(const char* path, std::vector<uint8_t>& outBytes)
{
    if(g_fileSystem == nullptr)
    {
        SPARK_LOG_ERROR("No file system backend is registered while reading '{}'.", path);
        return false;
    }
    return g_fileSystem->ReadFile(path, outBytes);
}

bool ReadFile(const char* path, std::vector<uint32_t>& outWords)
{
    std::vector<uint8_t> bytes;
    if(!ReadFile(path, bytes))
        return false;

    if(bytes.size() % sizeof(uint32_t) != 0)
    {
        SPARK_LOG_ERROR("File '{}' has a byte length that is not a multiple of 4.", path);
        return false;
    }

    std::vector<uint32_t> words(bytes.size() / sizeof(uint32_t));
    std::memcpy(words.data(), bytes.data(), bytes.size());
    outWords = std::move(words);
    return true;
}

}  // namespace spark::utils
