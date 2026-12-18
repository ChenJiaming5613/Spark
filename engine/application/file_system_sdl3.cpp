#include "file_system.h"

#include <memory>
#include <utility>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

#include "base/log.h"

namespace spark::application {

bool FileSystem::Init()
{
    const char* base = SDL_GetBasePath();
    if(!base)
        return false;
    m_basePath = base;
    return true;
}

bool FileSystem::ReadFile(const char* path, std::vector<uint8_t>& outBytes)
{
    if(!path || !*path)
        return false;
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
