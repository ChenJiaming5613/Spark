#include "file_system_sdl3.h"

#include <memory>
#include <utility>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

#include "base/log.h"

namespace spark::application {

FileSystemSDL3::FileSystemSDL3()
{
#ifndef __ANDROID__
    const char* basePath = SDL_GetBasePath();
    if(basePath != nullptr)
    {
        m_basePath    = basePath;
        m_hasBasePath = true;
    }
    else
    {
        SPARK_LOG_ERROR("SDL_GetBasePath failed: {}", SDL_GetError());
    }
#endif
}

bool FileSystemSDL3::ReadFile(const char* path, std::vector<uint8_t>& outBytes)
{
    if(!path || !*path)
        return false;
#ifndef __ANDROID__
    if(!m_hasBasePath)
    {
        SPARK_LOG_ERROR("Cannot resolve '{}' without an application base path.", path);
        return false;
    }
#endif

    const auto closeIO = [](SDL_IOStream* io) {
        if(io != nullptr)
            SDL_CloseIO(io);
    };
    std::unique_ptr<SDL_IOStream, decltype(closeIO)> io(SDL_IOFromFile((m_basePath + path).c_str(), "rb"), closeIO);
    if(!io)
        io.reset(SDL_IOFromFile((m_basePath + "assets/" + path).c_str(), "rb"));
    if(!io)
    {
        SPARK_LOG_ERROR("Failed to open file '{}': {}", path, SDL_GetError());
        return false;
    }

    const Sint64 size = SDL_GetIOSize(io.get());
    if(size < 0)
    {
        SPARK_LOG_ERROR("Failed to query the size of file '{}': {}", path, SDL_GetError());
        return false;
    }

    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    size_t               readTotal = 0;
    while(readTotal < bytes.size())
    {
        const size_t read = SDL_ReadIO(io.get(), bytes.data() + readTotal, bytes.size() - readTotal);
        if(read == 0)
        {
            SPARK_LOG_ERROR("Failed to read file '{}' completely: {}", path, SDL_GetError());
            return false;
        }
        readTotal += read;
    }

    outBytes = std::move(bytes);
    return true;
}

}  // namespace spark::application
