#include "context.h"
#include "utils/log.h"

namespace {
#ifdef _DEBUG
VKAPI_ATTR VkBool32 VKAPI_CALL DebugMessengerCallback(VkDebugUtilsMessageSeverityFlagBitsEXT      messageSeverity,
                                                      VkDebugUtilsMessageTypeFlagsEXT             messageType,
                                                      const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
                                                      void*                                       pUserData)
{
    return VK_FALSE;
}
#endif
}  // namespace

namespace spark::rhi {

QueueInfo::QueueInfo()
{
    queues.fill(VK_NULL_HANDLE);
    queueFamilyIndices.fill(VK_QUEUE_FAMILY_IGNORED);
}

Context::~Context()
{
    DestroyDevice();
    DestroyInstance();
}

bool Context::InitInstance(const char* const* instanceExtensions, uint32_t instanceExtensionCount)
{
    DestroyDevice();
    DestroyInstance();

    if(!CreateInstance(instanceExtensions, instanceExtensionCount))
    {
        DestroyInstance();
        SPARK_LOG_ERROR("[RHI] Failed to create Vulkan instance.");
        return false;
    }

    return true;
}

bool Context::InitDevice(const char* const* deviceExtensions, uint32_t deviceExtensionCount, VkSurfaceKHR surface)
{
    DestroyDevice();

    if(!CreateDevice(deviceExtensions, deviceExtensionCount, surface))
    {
        DestroyDevice();
        SPARK_LOG_ERROR("[RHI] Failed to create Vulkan device.");
        return false;
    }

    return true;
}

bool Context::CreateInstance(const char* const* instanceExtensions, uint32_t instanceExtensionCount)
{
    volkInitialize();
    std::vector extensions(instanceExtensions, instanceExtensions + instanceExtensionCount);
#ifdef _DEBUG
    extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    m_deviceFeatures.supportsDebugUtils = true;  // TODO: check if extension is supported
#endif

    VkInstanceCreateInfo createInfo{
        .sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext                   = nullptr,
        .pApplicationInfo        = &m_applicationInfo,
        .enabledLayerCount       = 0,
        .enabledExtensionCount   = static_cast<uint32_t>(extensions.size()),
        .ppEnabledExtensionNames = extensions.data(),
    };

#ifdef _DEBUG
    VkDebugUtilsMessengerCreateInfoEXT debugMessengerCreateInfo{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT
                           | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType     = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
                           | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = DebugMessengerCallback,
        .pUserData       = this,
    };

    const std::vector validationLayers = {"VK_LAYER_KHRONOS_validation"};
    createInfo.enabledLayerCount       = static_cast<uint32_t>(validationLayers.size());
    createInfo.ppEnabledLayerNames     = validationLayers.data();
    createInfo.pNext                   = &debugMessengerCreateInfo;
#endif

    if(vkCreateInstance(&createInfo, nullptr, &m_instance) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[RHI] Failed to create Vulkan instance.");
        return false;
    }

    volkLoadInstance(m_instance);
#ifdef _DEBUG
    if(m_deviceFeatures.supportsDebugUtils)
    {
        if(vkCreateDebugUtilsMessengerEXT(m_instance, &debugMessengerCreateInfo, nullptr, &m_debugMessenger) != VK_SUCCESS)
        {
            SPARK_LOG_ERROR("[RHI] Failed to create Vulkan debug messenger.");
            m_debugMessenger = VK_NULL_HANDLE;
        }
    }
#endif

    return false;
}

VkPhysicalDevice Context::PickPhysicalDevice(VkSurfaceKHR surface) const
{
    SPARK_ASSERT(m_instance != VK_NULL_HANDLE);

    uint32_t deviceCount = 0;
    if(vkEnumeratePhysicalDevices(m_instance, &deviceCount, nullptr) != VK_SUCCESS)
    {
        return VK_NULL_HANDLE;
    }

    if(deviceCount == 0)
    {
        return VK_NULL_HANDLE;
    }

    std::vector<VkPhysicalDevice> physicalDevices(deviceCount);
    if(vkEnumeratePhysicalDevices(m_instance, &deviceCount, physicalDevices.data()) != VK_SUCCESS)
    {
        return VK_NULL_HANDLE;
    }

    uint32_t maxDeviceScore  = 0;
    uint32_t bestDeviceIndex = deviceCount;
    for(uint32_t deviceIndex = 0; deviceIndex < deviceCount; ++deviceIndex)
    {
        VkPhysicalDevice           physicalDevice = physicalDevices[deviceIndex];
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(physicalDevice, &properties);
        if(properties.apiVersion < VK_API_VERSION_1_1)
        {
            continue;
        }

        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
        std::vector<VkQueueFamilyProperties> queueFamilyProperties(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilyProperties.data());

        bool supported = false;
        for(uint32_t queueFamilyIndex = 0; queueFamilyIndex < queueFamilyCount; ++queueFamilyIndex)
        {
            if((queueFamilyProperties[queueFamilyIndex].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0)
            {
                VkBool32 surfaceSupport = VK_FALSE;
                if(surface == VK_NULL_HANDLE
                   || (vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, queueFamilyIndex, surface, &surfaceSupport) == VK_SUCCESS
                       && surfaceSupport == VK_TRUE))
                {
                    supported = true;
                    break;
                }
            }
        }

        if(!supported)
        {
            continue;
        }

        uint32_t deviceScore = 0;
        switch(properties.deviceType)
        {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                deviceScore = 3;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                deviceScore = 2;
            case VK_PHYSICAL_DEVICE_TYPE_CPU:
                deviceScore = 1;
            default:
                deviceScore = 0;
        }

        if(deviceScore > maxDeviceScore)
        {
            maxDeviceScore  = deviceScore;
            bestDeviceIndex = deviceIndex;
        }
    }

    if(bestDeviceIndex == deviceCount)
    {
        SPARK_LOG_ERROR("[RHI] Failed to find suitable Vulkan physical device.");
        return VK_NULL_HANDLE;
    }

    VkPhysicalDevice           physicalDevice = physicalDevices[bestDeviceIndex];
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(physicalDevice, &properties);
    SPARK_LOG_INFO("[RHI] Selected Vulkan physical device: {}", properties.deviceName);
    return physicalDevice;
}

bool Context::CreateDevice(const char* const* deviceExtensions, uint32_t deviceExtensionCount, VkSurfaceKHR surface)
{
    SPARK_ASSERT(m_instance != VK_NULL_HANDLE);

    m_physicalDevice = PickPhysicalDevice(surface);
    if(m_physicalDevice == VK_NULL_HANDLE)
    {
        return false;
    }

    QueueCreationHelper queueCreationHelper(m_physicalDevice, surface);
    constexpr float     QueuePriority = 0.5F;

    if(!queueCreationHelper.FindSuitableQueue(QueueType::Graphics, VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT, 0, QueuePriority))
    {
        SPARK_LOG_ERROR("Could not find a suitable graphics queue.");
        return false;
    }

    // 优先选择非 Graphics 的 Compute 队列，再尝试其他空闲 Compute 队列
    if(!queueCreationHelper.FindSuitableQueue(QueueType::Compute, VK_QUEUE_COMPUTE_BIT, VK_QUEUE_GRAPHICS_BIT, QueuePriority)
       && !queueCreationHelper.FindSuitableQueue(QueueType::Compute, VK_QUEUE_COMPUTE_BIT, 0, QueuePriority))
    {
        queueCreationHelper.ReuseQueue(QueueType::Compute, QueueType::Graphics);
    }

    // 优先选择专用 Transfer 队列，再尝试非 Graphics 的空闲 Compute 队列
    if(!queueCreationHelper.FindSuitableQueue(QueueType::Transfer, VK_QUEUE_TRANSFER_BIT,
                                              VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT, QueuePriority)
       && !queueCreationHelper.FindSuitableQueue(QueueType::Transfer, VK_QUEUE_COMPUTE_BIT, VK_QUEUE_GRAPHICS_BIT, QueuePriority))
    {
        queueCreationHelper.ReuseQueue(QueueType::Transfer, QueueType::Compute);
    }

    const auto queueCreateInfos = queueCreationHelper.MakeQueueCreateInfos();

    VkDeviceCreateInfo createInfo{};
    createInfo.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount    = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos       = queueCreateInfos.data();
    createInfo.pEnabledFeatures        = &m_deviceFeatures.features;
    createInfo.enabledExtensionCount   = deviceExtensionCount;
    createInfo.ppEnabledExtensionNames = deviceExtensions;
    createInfo.enabledLayerCount       = 0;

    if(vkCreateDevice(m_physicalDevice, &createInfo, nullptr, &m_device) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[RHI] Failed to create Vulkan device.");
        return false;
    }

    volkLoadDevice(m_device);  // single device only
    return false;
}


void Context::DestroyDevice() {}

void Context::DestroyInstance() {}

Context::QueueCreationHelper::QueueCreationHelper(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface)
    : physicalDevice(physicalDevice)
    , surface(surface)
{
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
    queueFamilyProperties.resize(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilyProperties.data());
    queueFamilyProperties.resize(queueFamilyCount);

    queuePriorities.resize(queueFamilyCount);
    queueFamilyIndices.fill(VK_QUEUE_FAMILY_IGNORED);
    queueIndices.fill(0);
}

bool Context::QueueCreationHelper::FindSuitableQueue(QueueType queueType, VkQueueFlags requiredFlags, VkQueueFlags ignoredFlags, float queuePriority)
{
    SPARK_ASSERT(static_cast<std::size_t>(queueType) < QueueTypeCount);
    SPARK_ASSERT(queueFamilyIndices[static_cast<std::size_t>(queueType)] == VK_QUEUE_FAMILY_IGNORED);

    const bool requiresPresent = surface != VK_NULL_HANDLE && (requiredFlags & VK_QUEUE_GRAPHICS_BIT) != 0;

    for(uint32_t queueFamilyIndex = 0; queueFamilyIndex < queueFamilyProperties.size(); ++queueFamilyIndex)
    {
        const auto& properties = queueFamilyProperties[queueFamilyIndex];
        auto&       priorities = queuePriorities[queueFamilyIndex];

        if((properties.queueFlags & requiredFlags) != requiredFlags || (properties.queueFlags & ignoredFlags) != 0
           || priorities.size() >= properties.queueCount)
        {
            continue;
        }

        if(requiresPresent)
        {
            VkBool32 supported = VK_FALSE;
            const VkResult result = vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, queueFamilyIndex, surface, &supported);

            if(result != VK_SUCCESS || supported == VK_FALSE)
                continue;
        }

        const auto queueIndex = static_cast<uint32_t>(priorities.size());
        priorities.push_back(queuePriority);

        queueFamilyIndices[static_cast<std::size_t>(queueType)] = queueFamilyIndex;
        queueIndices[static_cast<std::size_t>(queueType)]       = queueIndex;
        return true;
    }

    return false;
}

void Context::QueueCreationHelper::ReuseQueue(QueueType target, QueueType source)
{
    const auto targetIndex = static_cast<std::size_t>(target);
    const auto sourceIndex = static_cast<std::size_t>(source);

    SPARK_ASSERT(targetIndex < QueueTypeCount && sourceIndex < QueueTypeCount);
    SPARK_ASSERT(queueFamilyIndices[targetIndex] == VK_QUEUE_FAMILY_IGNORED);
    SPARK_ASSERT(queueFamilyIndices[sourceIndex] != VK_QUEUE_FAMILY_IGNORED);

    queueFamilyIndices[targetIndex] = queueFamilyIndices[sourceIndex];
    queueIndices[targetIndex]       = queueIndices[sourceIndex];
}

std::vector<VkDeviceQueueCreateInfo> Context::QueueCreationHelper::MakeQueueCreateInfos() const
{
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;

    for(uint32_t queueFamilyIndex = 0; queueFamilyIndex < queuePriorities.size(); ++queueFamilyIndex)
    {
        const auto& priorities = queuePriorities[queueFamilyIndex];
        if(priorities.empty())
        {
            continue;
        }

        VkDeviceQueueCreateInfo info{.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        info.queueFamilyIndex = queueFamilyIndex;
        info.queueCount       = static_cast<uint32_t>(priorities.size());
        info.pQueuePriorities = priorities.data();
        queueCreateInfos.push_back(info);
    }

    return queueCreateInfos;
}

void Context::QueueCreationHelper::FillQueueInfo(VkDevice device, QueueInfo& queueInfo) const
{
    queueInfo.queueFamilyIndices = queueFamilyIndices;
    queueInfo.queues.fill(VK_NULL_HANDLE);

    for(uint8_t queueType = 0; queueType < QueueTypeCount; ++queueType)
    {
        const uint32_t queueFamilyIndex = queueFamilyIndices[queueType];
        if(queueFamilyIndex == VK_QUEUE_FAMILY_IGNORED)
        {
            continue;
        }

        vkGetDeviceQueue(device, queueFamilyIndex, queueIndices[queueType], &queueInfo.queues[queueType]);
    }
}

}  // namespace spark::rhi