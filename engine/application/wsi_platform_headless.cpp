#include "wsi_platform_headless.h"
#include "base/log.h"

namespace spark::application {

bool WSIPlatformHeadless::Init(const std::string& /*title*/, uint32_t width, uint32_t height)
{
    if(width == 0 || height == 0)
    {
        SPARK_LOG_ERROR("[Application] Headless output requires a non-zero width and height.");
        return false;
    }
    m_width  = width;
    m_height = height;
    return true;
}

}  // namespace spark::application
