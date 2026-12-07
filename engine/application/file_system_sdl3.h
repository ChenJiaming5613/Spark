#pragma once

#include <string>
#include <vector>

#include "utils/file.h"

namespace spark::application {

class FileSystemSDL3 final : public utils::IFileSystem
{
public:
    FileSystemSDL3();

    bool ReadFile(const char* path, std::vector<uint8_t>& outBytes) override;

private:
    std::string m_basePath;
#ifndef __ANDROID__
    bool m_hasBasePath = false;
#endif
};

}  // namespace spark::application
