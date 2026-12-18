#include "application_platform.h"

#include "base/log.h"

namespace spark::application {

struct ApplicationPlatform::Impl
{
};
ApplicationPlatform::ApplicationPlatform()  = default;
ApplicationPlatform::~ApplicationPlatform() = default;

bool ApplicationPlatform::PollEvents()
{
    return true;
}
bool ApplicationPlatform::SetRelativeMouseMode(bool enabled)
{
    return !enabled;
}
bool ApplicationPlatform::PrefersTouchInput() const
{
    return false;
}
bool ApplicationPlatform::ConsumeResizeRequest()
{
    return false;
}
VkSurfaceKHR ApplicationPlatform::CreateSurface(VkInstance)
{
    return VK_NULL_HANDLE;
}
std::vector<const char*> ApplicationPlatform::GetInstanceExtensions()
{
    return {};
}
std::vector<const char*> ApplicationPlatform::GetDeviceExtensions()
{
    return {};
}

bool ApplicationPlatform::Init(const std::string& /*title*/, uint32_t width, uint32_t height)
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

void ApplicationPlatform::SyncInitialState()
{
    if(!m_inputTracker)
    {
        return;
    }
    m_inputTracker->SeedWindowState(true, math::vec2{static_cast<float>(m_width), static_cast<float>(m_height)});
}

}  // namespace spark::application
