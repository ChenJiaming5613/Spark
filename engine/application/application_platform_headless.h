#pragma once

#include <string>

#include "application/application_platform.h"

namespace spark::application {

class ApplicationPlatformHeadless final : public ApplicationPlatform
{
public:
    bool Init(const std::string& title, uint32_t width, uint32_t height) override;

    bool PollEvents() override { return true; }

    VkSurfaceKHR CreateSurface(VkInstance) override { return VK_NULL_HANDLE; }

    std::vector<const char*> GetInstanceExtensions() override { return {}; }

    std::vector<const char*> GetDeviceExtensions() override { return {}; }

    uint32_t GetSurfaceWidth() override { return m_width; }

    uint32_t GetSurfaceHeight() override { return m_height; }

    // Headless always has no real mouse; disabling is idempotent success.
    bool SetRelativeMouseMode(bool enabled) override { return !enabled; }

    void SyncInitialState() override;

private:
    uint32_t m_width  = 0;
    uint32_t m_height = 0;
};

}  // namespace spark::application
