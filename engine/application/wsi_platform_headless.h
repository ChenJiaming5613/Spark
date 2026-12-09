#pragma once

#include <string>
#include "rhi/wsi.h"

namespace spark::application {

class WSIPlatformHeadless final : public rhi::WSIPlatform
{
public:
    bool Init(const std::string& title, uint32_t width, uint32_t height) override;

    bool PollEvents() override { return true; }

    VkSurfaceKHR CreateSurface(VkInstance /*instance*/) override { return VK_NULL_HANDLE; }

    std::vector<const char*> GetInstanceExtensions() override { return {}; }

    std::vector<const char*> GetDeviceExtensions() override { return {}; }

    uint32_t GetSurfaceWidth() override { return m_width; }

    uint32_t GetSurfaceHeight() override { return m_height; }

private:
    uint32_t m_width  = 0;
    uint32_t m_height = 0;
};

}  // namespace spark::application
