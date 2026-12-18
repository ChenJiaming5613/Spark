#include "file_system.h"

#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>

namespace spark::application {

bool FileSystem::Init()
{
    std::error_code ec;
    m_basePath = std::filesystem::current_path(ec).string();
    return !ec;
}

bool FileSystem::ReadFile(const char* path, std::vector<uint8_t>& outBytes)
{
    if(!path || !*path || m_basePath.empty())
        return false;

    const std::filesystem::path root(m_basePath);
    constexpr auto              mode = std::ios::binary | std::ios::ate;
    std::ifstream               file(root / path, mode);
    if(!file)
        file.open(root / "assets" / path, mode);
    if(!file)
        return false;

    const std::streamoff size = file.tellg();
    if(size < 0 || static_cast<uint64_t>(size) > outBytes.max_size() || size > (std::numeric_limits<std::streamsize>::max)())
        return false;

    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if(!file.seekg(0) || (size && !file.read(reinterpret_cast<char*>(bytes.data()), size)))
        return false;
    outBytes = std::move(bytes);
    return true;
}

}  // namespace spark::application
