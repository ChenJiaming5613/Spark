#pragma once

#include <vulkan/vulkan.h>

#include <string>
#include <vector>

namespace spark::rhi::vk {

class IWSI
{
public:
    virtual ~IWSI() = default;

    virtual std::vector<std::string> GetVulkanInstanceExtensions() const = 0;
    virtual std::vector<std::string> GetVulkanDeviceExtensions() const   = 0;

    virtual VkSurfaceKHR CreateVulkanSurface(VkInstance instance) = 0;
    virtual void         DestroyVulkanSurface(VkInstance instance, VkSurfaceKHR surface) = 0;
};

}  // namespace spark::rhi::vk
