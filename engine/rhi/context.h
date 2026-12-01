#pragma once

#include <cstdint>
#include <volk.h>
#include "utils/intrusive.h"

namespace spark::rhi {

enum class QueueType : uint8_t
{
    Graphics,
    Compute,
    Transfer,
    Count,
};

struct QueueInfo
{
    QueueInfo();
    VkQueue  queues[static_cast<uint8_t>(QueueType::Count)];
    uint32_t queueFamilyIndices[static_cast<uint8_t>(QueueType::Count)];
};

struct DeviceFeatures
{
};

class Context : public IntrusivePtrEnabled<Context, std::default_delete<Context>, MultiThreadCounter>
{
public:
    Context()                          = default;
    Context(const Context&)            = delete;
    Context& operator=(const Context&) = delete;

    ~Context();

    void SetApplicationInfo(const VkApplicationInfo& applicationInfo) { m_applicationInfo = applicationInfo; }

    bool InitInstance(const char* const* instanceExtensions, uint32_t instanceExtensionCount);

    bool InitDevice(const char* const* deviceExtensions, uint32_t deviceExtensionCount);

    VkInstance GetInstance() const { return m_instance; }

    VkPhysicalDevice GetPhysicalDevice() const { return m_physicalDevice; }

    VkDevice GetDevice() const { return m_device; }

    const QueueInfo& GetQueueInfo() const { return m_queueInfo; }

    const VkPhysicalDeviceProperties& GetPhysicalDeviceProperties() const { return m_physicalDeviceProperties; }

    const VkPhysicalDeviceMemoryProperties& GetPhysicalDeviceMemoryProperties() const
    {
        return m_physicalDeviceMemoryProperties;
    }

    const DeviceFeatures& GetDeviceFeatures() const { return m_deviceFeatures; }

private:
    bool CreateInstance(const char* const* instanceExtensions, uint32_t instanceExtensionCount);

    bool CreateDevice(const char* const* deviceExtensions, uint32_t deviceExtensionCount);

    void DestroyDevice();

    void DestroyInstance();

    VkApplicationInfo m_applicationInfo{
        .sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pNext              = nullptr,
        .pApplicationName   = "Spark",
        .applicationVersion = VK_MAKE_VERSION(0, 0, 0),
        .pEngineName        = "Spark",
        .engineVersion      = VK_MAKE_VERSION(0, 0, 0),
        .apiVersion         = VK_API_VERSION_1_1,
    };
    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    QueueInfo        m_queueInfo;

    VkPhysicalDeviceProperties       m_physicalDeviceProperties{};
    VkPhysicalDeviceMemoryProperties m_physicalDeviceMemoryProperties{};
    DeviceFeatures                   m_deviceFeatures;

#ifdef _DEBUG
    VkDebugUtilsMessengerEXT m_debugMessenger = VK_NULL_HANDLE;
#endif
};

using ContextHandle = IntrusivePtr<Context>;

}  // namespace spark::rhi