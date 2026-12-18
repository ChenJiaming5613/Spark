#pragma once

#include <string>
#include "utils/file.h"

namespace spark::application {

class FileSystem final : public utils::IFileSystem
{
public:
    [[nodiscard]] bool Init();
    bool ReadFile(const char* path, std::vector<uint8_t>& outBytes) override;

private:
    std::string m_basePath;
};

}  // namespace spark::application
