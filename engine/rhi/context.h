#pragma once

#include <array>
#include <vector>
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

enum class CommandBufferType : std::uint8_t
{
    Generic       = static_cast<uint8_t>(QueueType::Graphics),
    AsyncCompute  = static_cast<uint8_t>(QueueType::Compute),
    AsyncTransfer = static_cast<uint8_t>(QueueType::Transfer),
    Count         = static_cast<uint8_t>(QueueType::Count),
};

inline constexpr std::size_t QueueTypeCount = static_cast<uint8_t>(QueueType::Count);

struct QueueInfo
{
    QueueInfo();
    std::array<VkQueue, static_cast<uint8_t>(QueueType::Count)>  queues{};
    std::array<uint32_t, static_cast<uint8_t>(QueueType::Count)> queueFamilyIndices{};
    uint32_t                                                     presentableQueueMask = 0;
};

struct DeviceFeatures
{
    bool                     supportsDebugUtils  = false;
    bool                     supportsPresentId   = false;
    bool                     supportsPresentWait = false;
    VkPhysicalDeviceFeatures features            = {};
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

    bool InitDevice(const char* const* deviceExtensions, uint32_t deviceExtensionCount, VkSurfaceKHR surface);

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

    VkPhysicalDevice PickPhysicalDevice(VkSurfaceKHR surface) const;

    bool CreateDevice(const char* const* deviceExtensions, uint32_t deviceExtensionCount, VkSurfaceKHR surface);

    void DestroyDevice();

    void DestroyInstance();

    class QueueCreationHelper
    {
    public:
        QueueCreationHelper(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface);

        bool FindSuitableQueue(QueueType queueType, VkQueueFlags requiredFlags, VkQueueFlags ignoredFlags, float queuePriority);

        void ReuseQueue(QueueType target, QueueType source);

        std::vector<VkDeviceQueueCreateInfo> MakeQueueCreateInfos() const;

        void FillQueueInfo(VkDevice device, QueueInfo& queueInfo) const;

    private:
        VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
        VkSurfaceKHR     m_surface        = VK_NULL_HANDLE;

        std::vector<VkQueueFamilyProperties> m_queueFamilyProperties;
        std::vector<std::vector<float>>      m_queuePriorities;

        std::array<uint32_t, QueueTypeCount> m_queueFamilyIndices{};
        std::array<uint32_t, QueueTypeCount> m_queueIndices{};  // queue index in queueFamily
    };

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