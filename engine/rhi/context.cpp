#include <algorithm>
#include <cstring>
#include "context.h"
#include "base/log.h"

namespace {
#ifdef _DEBUG
VKAPI_ATTR VkBool32 VKAPI_CALL DebugMessengerCallback(VkDebugUtilsMessageSeverityFlagBitsEXT      messageSeverity,
                                                      VkDebugUtilsMessageTypeFlagsEXT             messageType,
                                                      const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
                                                      void*                                       pUserData)
{
    static_cast<void>(pUserData);

    if(pCallbackData == nullptr)
    {
        return VK_FALSE;
    }

    const char* messageIdName = pCallbackData->pMessageIdName != nullptr ? pCallbackData->pMessageIdName : "N/A";
    const char* message       = pCallbackData->pMessage != nullptr ? pCallbackData->pMessage : "";

    const char* messageTypeName = "General";
    if((messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT) != 0)
    {
        messageTypeName = "Validation";
    }
    else if((messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT) != 0)
    {
        messageTypeName = "Performance";
    }

    switch(messageSeverity)
    {
        case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT:
            SPARK_LOG_TRACE("[RHI][{}][{}: {}] {}", messageTypeName, messageIdName, pCallbackData->messageIdNumber, message);
            break;
        case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
            SPARK_LOG_INFO("[RHI][{}][{}: {}] {}", messageTypeName, messageIdName, pCallbackData->messageIdNumber, message);
            break;
        case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
            SPARK_LOG_WARN("[RHI][{}][{}: {}] {}", messageTypeName, messageIdName, pCallbackData->messageIdNumber, message);
            break;
        case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
            SPARK_LOG_ERROR("[RHI][{}][{}: {}] {}", messageTypeName, messageIdName, pCallbackData->messageIdNumber, message);
            break;
        default:
            SPARK_LOG_DEBUG("[RHI][{}][{}: {}] {}", messageTypeName, messageIdName, pCallbackData->messageIdNumber, message);
            break;
    }

    return VK_FALSE;
}
#endif

bool CheckInstanceExtensionsSupport(const std::vector<const char*>& requiredInstanceExtensions)
{
    uint32_t extensionCount = 0;
    if(vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[RHI] Failed to enumerate instance extension properties.");
        return false;
    }

    std::vector<VkExtensionProperties> extensions(extensionCount);
    if(extensionCount > 0)
    {
        if(vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, extensions.data()) != VK_SUCCESS)
        {
            SPARK_LOG_ERROR("[RHI] Failed to enumerate instance extension properties.");
            return false;
        }
    }

    for(const char* requiredExtension : requiredInstanceExtensions)
    {
        if(requiredExtension == nullptr)
        {
            SPARK_LOG_ERROR("[RHI] Required instance extension name is null.");
            return false;
        }

        const bool supported =
            std::any_of(extensions.begin(), extensions.end(), [requiredExtension](const VkExtensionProperties& extension) {
                return std::strcmp(extension.extensionName, requiredExtension) == 0;
            });
        if(!supported)
        {
            SPARK_LOG_ERROR("[RHI] Required instance extension is not supported: {}.", requiredExtension);
            return false;
        }
    }

    return true;
}

bool HasDeviceExtension(VkPhysicalDevice physicalDevice, const char* name)
{
    uint32_t extensionCount = 0;
    if(vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[RHI] Failed to enumerate device extension properties.");
        return false;
    }

    std::vector<VkExtensionProperties> extensions(extensionCount);
    if(extensionCount > 0
       && vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data()) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[RHI] Failed to enumerate device extension properties.");
        return false;
    }

    return std::any_of(extensions.begin(), extensions.end(), [name](const VkExtensionProperties& extension) {
        return std::strcmp(extension.extensionName, name) == 0;
    });
}

bool CheckInstanceLayersSupport(const std::vector<const char*>& requiredInstanceLayers)
{
    uint32_t layerCount = 0;
    if(vkEnumerateInstanceLayerProperties(&layerCount, nullptr) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[RHI] Failed to enumerate instance layer properties.");
        return false;
    }

    std::vector<VkLayerProperties> layers(layerCount);
    if(layerCount > 0)
    {
        if(vkEnumerateInstanceLayerProperties(&layerCount, layers.data()) != VK_SUCCESS)
        {
            SPARK_LOG_ERROR("[RHI] Failed to enumerate instance layer properties.");
            return false;
        }
    }

    for(const char* requiredLayer : requiredInstanceLayers)
    {
        if(requiredLayer == nullptr)
        {
            SPARK_LOG_ERROR("[RHI] Required instance layer name is null.");
            return false;
        }

        const bool supported = std::any_of(layers.begin(), layers.end(), [requiredLayer](const VkLayerProperties& layer) {
            return std::strcmp(layer.layerName, requiredLayer) == 0;
        });
        if(!supported)
        {
            SPARK_LOG_ERROR("[RHI] Required instance layer is not supported: {}.", requiredLayer);
            return false;
        }
    }

    return true;
}

int32_t CalcPhysicalDeviceScore(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface)
{
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(physicalDevice, &properties);
    if(properties.apiVersion < VK_API_VERSION_1_1)
    {
        return -1;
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
        return -1;
    }

    int32_t deviceScore = 0;
    switch(properties.deviceType)
    {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
            deviceScore = 3;
            break;
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
            deviceScore = 2;
            break;
        case VK_PHYSICAL_DEVICE_TYPE_CPU:
            deviceScore = 1;
            break;
        default:
            deviceScore = 0;
            break;
    }

    return deviceScore;
}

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

    if(!CheckInstanceExtensionsSupport(extensions))
    {
        return false;
    }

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

    if(!CheckInstanceLayersSupport(validationLayers))
    {
        return false;
    }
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

    return true;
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

    int32_t  maxDeviceScore  = 0;
    uint32_t bestDeviceIndex = deviceCount;
    for(uint32_t deviceIndex = 0; deviceIndex < deviceCount; ++deviceIndex)
    {
        VkPhysicalDevice physicalDevice = physicalDevices[deviceIndex];

        const int32_t deviceScore = CalcPhysicalDeviceScore(physicalDevice, surface);
        if(deviceScore < 0)
        {
            continue;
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

    // Prefer a compute queue without graphics capability, then any other free compute queue; fall back to reusing the graphics queue.
    if(!queueCreationHelper.FindSuitableQueue(QueueType::Compute, VK_QUEUE_COMPUTE_BIT, VK_QUEUE_GRAPHICS_BIT, QueuePriority)
       && !queueCreationHelper.FindSuitableQueue(QueueType::Compute, VK_QUEUE_COMPUTE_BIT, 0, QueuePriority))
    {
        queueCreationHelper.ReuseQueue(QueueType::Compute, QueueType::Graphics);
    }

    // Prefer a dedicated transfer queue, then a free compute queue without graphics capability; fall back to reusing the compute queue.
    if(!queueCreationHelper.FindSuitableQueue(QueueType::Transfer, VK_QUEUE_TRANSFER_BIT,
                                              VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT, QueuePriority)
       && !queueCreationHelper.FindSuitableQueue(QueueType::Transfer, VK_QUEUE_COMPUTE_BIT, VK_QUEUE_GRAPHICS_BIT, QueuePriority))
    {
        queueCreationHelper.ReuseQueue(QueueType::Transfer, QueueType::Compute);
    }

    const auto queueCreateInfos = queueCreationHelper.MakeQueueCreateInfos();

    std::vector<const char*> enabledExtensions(deviceExtensions, deviceExtensions + deviceExtensionCount);
    const bool wantsSwapchain = std::any_of(enabledExtensions.begin(), enabledExtensions.end(), [](const char* name) {
        return std::strcmp(name, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
    });
    const bool hasPresentIdExtension = wantsSwapchain && HasDeviceExtension(m_physicalDevice, VK_KHR_PRESENT_ID_EXTENSION_NAME);
    const bool hasPresentWaitExtension = wantsSwapchain && HasDeviceExtension(m_physicalDevice, VK_KHR_PRESENT_WAIT_EXTENSION_NAME);

    VkPhysicalDeviceFeatures2 features2{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    VkPhysicalDevicePresentIdFeaturesKHR presentIdFeatures{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR};
    VkPhysicalDevicePresentWaitFeaturesKHR presentWaitFeatures{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
    if(hasPresentIdExtension && hasPresentWaitExtension)
    {
        features2.pNext         = &presentIdFeatures;
        presentIdFeatures.pNext = &presentWaitFeatures;
    }
    vkGetPhysicalDeviceFeatures2(m_physicalDevice, &features2);

    m_deviceFeatures.features.textureCompressionBC = features2.features.textureCompressionBC;

    const bool canUsePresentWait = hasPresentIdExtension && hasPresentWaitExtension
                                   && presentIdFeatures.presentId == VK_TRUE && presentWaitFeatures.presentWait == VK_TRUE;
    if(canUsePresentWait)
    {
        enabledExtensions.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME);
        enabledExtensions.push_back(VK_KHR_PRESENT_WAIT_EXTENSION_NAME);
        features2.features              = m_deviceFeatures.features;
        presentIdFeatures.presentId     = VK_TRUE;
        presentWaitFeatures.presentWait = VK_TRUE;
    }
    m_deviceFeatures.supportsPresentId   = canUsePresentWait;
    m_deviceFeatures.supportsPresentWait = canUsePresentWait;
    if(wantsSwapchain && !canUsePresentWait)
    {
        SPARK_LOG_WARN("[RHI] Present ID/wait is unavailable; swapchain rebuild will use the device-idle fallback.");
    }

    VkDeviceCreateInfo createInfo{};
    createInfo.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount    = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos       = queueCreateInfos.data();
    createInfo.pEnabledFeatures        = canUsePresentWait ? nullptr : &m_deviceFeatures.features;
    createInfo.pNext                   = canUsePresentWait ? &features2 : nullptr;
    createInfo.enabledExtensionCount   = static_cast<uint32_t>(enabledExtensions.size());
    createInfo.ppEnabledExtensionNames = enabledExtensions.data();
    createInfo.enabledLayerCount       = 0;

    if(vkCreateDevice(m_physicalDevice, &createInfo, nullptr, &m_device) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[RHI] Failed to create Vulkan device.");
        return false;
    }

    volkLoadDevice(m_device);  // single device only

    queueCreationHelper.FillQueueInfo(m_device, m_queueInfo);

    vkGetPhysicalDeviceProperties(m_physicalDevice, &m_physicalDeviceProperties);
    vkGetPhysicalDeviceMemoryProperties(m_physicalDevice, &m_physicalDeviceMemoryProperties);
    return true;
}


void Context::DestroyDevice()
{
    if(m_device != VK_NULL_HANDLE)
    {
        vkDeviceWaitIdle(m_device);
        vkDestroyDevice(m_device, nullptr);
        m_device = VK_NULL_HANDLE;
    }
}

void Context::DestroyInstance()
{
#ifdef _DEBUG
    if(m_debugMessenger != VK_NULL_HANDLE)
    {
        vkDestroyDebugUtilsMessengerEXT(m_instance, m_debugMessenger, nullptr);
        m_debugMessenger = VK_NULL_HANDLE;
    }
#endif

    if(m_instance != VK_NULL_HANDLE)
    {
        vkDestroyInstance(m_instance, nullptr);
        m_instance = VK_NULL_HANDLE;
    }
}

Context::QueueCreationHelper::QueueCreationHelper(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface)
    : m_physicalDevice(physicalDevice)
    , m_surface(surface)
{
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
    m_queueFamilyProperties.resize(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, m_queueFamilyProperties.data());
    m_queueFamilyProperties.resize(queueFamilyCount);

    m_queuePriorities.resize(queueFamilyCount);
    m_queueFamilyIndices.fill(VK_QUEUE_FAMILY_IGNORED);
    m_queueIndices.fill(0);
}

bool Context::QueueCreationHelper::FindSuitableQueue(QueueType queueType, VkQueueFlags requiredFlags, VkQueueFlags ignoredFlags, float queuePriority)
{
    SPARK_ASSERT(static_cast<std::size_t>(queueType) < QueueTypeCount);
    SPARK_ASSERT(m_queueFamilyIndices[static_cast<std::size_t>(queueType)] == VK_QUEUE_FAMILY_IGNORED);

    const bool requiresPresent = m_surface != VK_NULL_HANDLE && (requiredFlags & VK_QUEUE_GRAPHICS_BIT) != 0;

    for(uint32_t queueFamilyIndex = 0; queueFamilyIndex < m_queueFamilyProperties.size(); ++queueFamilyIndex)
    {
        const auto& properties = m_queueFamilyProperties[queueFamilyIndex];
        auto&       priorities = m_queuePriorities[queueFamilyIndex];

        if((properties.queueFlags & requiredFlags) != requiredFlags || (properties.queueFlags & ignoredFlags) != 0
           || priorities.size() >= properties.queueCount)
        {
            continue;
        }

        if(requiresPresent)
        {
            VkBool32 supported = VK_FALSE;

            if(const VkResult result = vkGetPhysicalDeviceSurfaceSupportKHR(m_physicalDevice, queueFamilyIndex, m_surface, &supported);
               result != VK_SUCCESS || supported == VK_FALSE)
            {
                continue;
            }
        }

        const auto queueIndex = static_cast<uint32_t>(priorities.size());
        priorities.push_back(queuePriority);

        m_queueFamilyIndices[static_cast<std::size_t>(queueType)] = queueFamilyIndex;
        m_queueIndices[static_cast<std::size_t>(queueType)]       = queueIndex;
        return true;
    }

    return false;
}

void Context::QueueCreationHelper::ReuseQueue(QueueType target, QueueType source)
{
    const auto targetIndex = static_cast<std::size_t>(target);
    const auto sourceIndex = static_cast<std::size_t>(source);

    SPARK_ASSERT(targetIndex < QueueTypeCount && sourceIndex < QueueTypeCount);
    SPARK_ASSERT(m_queueFamilyIndices[targetIndex] == VK_QUEUE_FAMILY_IGNORED);
    SPARK_ASSERT(m_queueFamilyIndices[sourceIndex] != VK_QUEUE_FAMILY_IGNORED);

    m_queueFamilyIndices[targetIndex] = m_queueFamilyIndices[sourceIndex];
    m_queueIndices[targetIndex]       = m_queueIndices[sourceIndex];
}

std::vector<VkDeviceQueueCreateInfo> Context::QueueCreationHelper::MakeQueueCreateInfos() const
{
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;

    for(uint32_t queueFamilyIndex = 0; queueFamilyIndex < m_queuePriorities.size(); ++queueFamilyIndex)
    {
        const auto& priorities = m_queuePriorities[queueFamilyIndex];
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
    queueInfo.queueFamilyIndices = m_queueFamilyIndices;
    queueInfo.queues.fill(VK_NULL_HANDLE);

    uint32_t presentableQueueMask = 0;
    for(uint8_t queueType = 0; queueType < QueueTypeCount; ++queueType)
    {
        const uint32_t queueFamilyIndex = m_queueFamilyIndices[queueType];
        if(queueFamilyIndex == VK_QUEUE_FAMILY_IGNORED)
        {
            continue;
        }

        vkGetDeviceQueue(device, queueFamilyIndex, m_queueIndices[queueType], &queueInfo.queues[queueType]);
        VkBool32 supported = VK_FALSE;
        if(m_surface != VK_NULL_HANDLE
           && vkGetPhysicalDeviceSurfaceSupportKHR(m_physicalDevice, queueFamilyIndex, m_surface, &supported) == VK_SUCCESS
           && supported == VK_TRUE)
        {
            presentableQueueMask |= 1U << queueType;
        }
    }

    queueInfo.presentableQueueMask = presentableQueueMask;
}

}  // namespace spark::rhi