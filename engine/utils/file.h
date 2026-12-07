#pragma once

#include <cstdint>
#include <vector>

namespace spark::utils {

class IFileSystem
{
public:
    virtual ~IFileSystem() = default;

    virtual bool ReadFile(const char* path, std::vector<uint8_t>& outBytes) = 0;
};

// The backend is borrowed and must outlive its registration.
void         SetFileSystem(IFileSystem* fileSystem);
IFileSystem* GetFileSystem();

bool ReadFile(const char* path, std::vector<uint8_t>& outBytes);
bool ReadFile(const char* path, std::vector<uint32_t>& outWords);

}  // namespace spark::utils
