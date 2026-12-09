#include "png_writer.h"
#include <fstream>
#include <limits>
#include <vector>
#include "base/log.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

namespace spark::utils {
namespace {

void WriteToStream(void* context, void* data, int size)
{
    auto* stream = static_cast<std::ofstream*>(context);
    stream->write(static_cast<const char*>(data), size);
}

}  // namespace

bool WritePng(const std::filesystem::path& path,
              uint32_t                     width,
              uint32_t                     height,
              uint32_t                     rowPitch,
              bool                         bgra,
              std::span<const std::byte>   bytes,
              std::string&                 outError)
{
    if(width == 0 || height == 0 || rowPitch != width * 4 || bytes.size() != static_cast<size_t>(width) * height * 4)
    {
        outError = "captured frame has an invalid size or pitch";
        return false;
    }

    const auto maxInt = static_cast<uint64_t>((std::numeric_limits<int>::max)());
    if(width > maxInt || height > maxInt || rowPitch > maxInt)
    {
        outError = "captured frame exceeds the PNG encoder limits";
        return false;
    }

    std::vector<std::byte> rgba(bytes.size());
    if(bgra)
    {
        for(size_t i = 0; i < bytes.size(); i += 4)
        {
            rgba[i + 0] = bytes[i + 2];
            rgba[i + 1] = bytes[i + 1];
            rgba[i + 2] = bytes[i + 0];
            rgba[i + 3] = std::byte{255};
        }
    }
    else
    {
        for(size_t i = 0; i < bytes.size(); i += 4)
        {
            rgba[i + 0] = bytes[i + 0];
            rgba[i + 1] = bytes[i + 1];
            rgba[i + 2] = bytes[i + 2];
            rgba[i + 3] = std::byte{255};
        }
    }

    std::error_code ec;
    const auto      parent = path.parent_path();
    if(!parent.empty())
    {
        std::filesystem::create_directories(parent, ec);
        if(ec)
        {
            outError = "cannot create output directory: " + parent.string();
            return false;
        }
    }

    const std::filesystem::path temporary = path.string() + ".tmp";
    std::ofstream               stream(temporary, std::ios::binary);
    if(!stream)
    {
        outError = "cannot open temporary PNG: " + temporary.string();
        return false;
    }

    const bool encoded = stbi_write_png_to_func(&WriteToStream, &stream, static_cast<int>(width),
                                                static_cast<int>(height), 4, rgba.data(), static_cast<ptrdiff_t>(rowPitch))
                         != 0;
    stream.close();
    if(!encoded || !stream)
    {
        std::filesystem::remove(temporary, ec);
        outError = !encoded ? "failed to encode PNG with stb_image_write" : "cannot write temporary PNG: " + temporary.string();
        return false;
    }

    std::filesystem::rename(temporary, path, ec);
    if(ec)
    {
        std::filesystem::remove(temporary, ec);
        outError = "cannot move temporary PNG to target: " + path.string();
        return false;
    }

    SPARK_LOG_INFO("[Utils] Saved PNG: {}", path.string());
    return true;
}

}  // namespace spark::utils
