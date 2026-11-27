#pragma once

#include "rhi/wsi.h"

namespace spark::application {

class WSIPlatformHeadless : public rhi::WSIPlatform
{
public:
    VkSurfaceKHR             CreateSurface(VkInstance /*instance*/) override { return VK_NULL_HANDLE; }
    std::vector<const char*> GetInstanceExtensions() override { return {}; }
    std::vector<const char*> GetDeviceExtensions() override { return {}; }
};

}  // namespace spark::application
