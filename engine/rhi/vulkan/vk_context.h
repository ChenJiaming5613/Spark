#pragma once
#include <volk.h>
#include <VkBootstrap.h>

#include <cstdint>

namespace spark::rhi::vk {

struct ContextDesc
{
    uint32_t    apiVersion             = VK_API_VERSION_1_1;
    bool        enableValidationLayers = false;
    bool        useDebugMessenger      = false;
    const char* appName                = "Spark";
    const char* engineName             = "Spark";
};

class Context
{
public:
    explicit Context(const ContextDesc& desc = {});
    ~Context();

    Context(const Context&)            = delete;
    Context& operator=(const Context&) = delete;

    bool InitializeInstance();
    bool InitializeDevice(void* surface);
    void Destroy();

    VkInstance       GetInstance() const;
    VkDevice         GetDevice() const;
    VkPhysicalDevice GetPhysicalDevice() const;
    VkQueue          GetQueue() const;
    uint32_t         GetQueueFamilyIndex() const;

private:
    ContextDesc m_desc;

    vkb::Instance       m_instance;
    vkb::PhysicalDevice m_physicalDevice;
    vkb::Device         m_device;

    VkSurfaceKHR m_surface          = VK_NULL_HANDLE;
    VkQueue      m_queue            = VK_NULL_HANDLE;
    uint32_t     m_queueFamilyIndex = 0;
};

}  // namespace spark::rhi::vk
