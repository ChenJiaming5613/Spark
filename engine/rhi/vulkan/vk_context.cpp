#include "vk_context.h"
#include "vk_queue.h"
#include "vk_wsi.h"

#include <algorithm>
#include <string>
#include <utils/log.h>
#include <vector>

namespace spark::rhi::vk {
namespace {

void LogError(const char* operation, const vkb::Error& error)
{
    SPARK_LOG_ERROR("[VulkanContext] {} failed: {} (VkResult={})", operation, error.type.message(),
                    static_cast<int>(error.vk_result));
    for(const std::string& reason : error.detailed_failure_reasons)
    {
        SPARK_LOG_ERROR("  {}", reason);
    }
}

void LogError(const char* operation, std::error_code error)
{
    SPARK_LOG_ERROR("[VulkanContext] {} failed: {}", operation, error.message());
}

uint32_t ToVkApiVersion(const Version& version)
{
    return VK_MAKE_API_VERSION(0, version.major, version.minor, version.patch);
}

}  // namespace

Context::Context(const ContextDesc& desc)
    : m_desc(desc)
{
}

Context::~Context()
{
    Destroy();
}

GraphicsAPI Context::GetGraphicsAPI() const
{
    return m_desc.api;
}

const ContextDesc& Context::GetDesc() const
{
    return m_desc;
}

QueueHandle Context::GetQueue(QueueType type, uint32_t index)
{
    if(index != 0)
    {
        return nullptr;
    }

    if(type == QueueType::eGraphics)
    {
        return m_graphicsQueue;
    }

    SPARK_LOG_ERROR("[VulkanContext] requested queue type {} is not available", static_cast<int>(type));
    return nullptr;
}

void* Context::GetNativeInstance() const
{
    return reinterpret_cast<void*>(m_instance.instance);
}

void* Context::GetNativePhysicalDevice() const
{
    return reinterpret_cast<void*>(m_physicalDevice.physical_device);
}

void* Context::GetNativeDevice() const
{
    return reinterpret_cast<void*>(m_device.device);
}

VkInstance Context::GetVkInstance() const
{
    return m_instance.instance;
}

VkPhysicalDevice Context::GetVkPhysicalDevice() const
{
    return m_physicalDevice.physical_device;
}

VkDevice Context::GetVkDevice() const
{
    return m_device.device;
}

bool Context::Initialize()
{
    if(m_desc.api != GraphicsAPI::eVulkan || !std::holds_alternative<VulkanContextDesc>(m_desc.backendDesc))
    {
        SPARK_LOG_ERROR("[VulkanContext] ContextDesc is not configured for Vulkan");
        return false;
    }

    const auto& vkDesc = std::get<VulkanContextDesc>(m_desc.backendDesc);

    if(volkInitialize() != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[VulkanContext] volkInitialize failed");
        return false;
    }

    m_wsi = static_cast<IWSI*>(vkDesc.wsi);

    std::vector<std::string> ownedInstanceExtensions;
    const auto addInstanceExtension = [&ownedInstanceExtensions](const std::string& extension) {
        if(std::find(ownedInstanceExtensions.begin(), ownedInstanceExtensions.end(), extension) ==
           ownedInstanceExtensions.end())
        {
            ownedInstanceExtensions.push_back(extension);
        }
    };

    if(m_wsi)
    {
        for(const std::string& extension : m_wsi->GetVulkanInstanceExtensions())
        {
            addInstanceExtension(extension);
        }
    }

    for(const std::string& extension : vkDesc.instanceExtensions)
    {
        addInstanceExtension(extension);
    }

    if(vkDesc.enableDebugUtils)
    {
        addInstanceExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    std::vector<const char*> instanceExtensions;
    instanceExtensions.reserve(ownedInstanceExtensions.size());
    for(const std::string& extension : ownedInstanceExtensions)
    {
        instanceExtensions.push_back(extension.c_str());
    }

    vkb::InstanceBuilder builder(vkGetInstanceProcAddr);
    builder.set_app_name("Spark")
        .set_engine_name("Spark")
        .require_api_version(ToVkApiVersion(vkDesc.apiVersion))
        .enable_extensions(instanceExtensions);

    if(vkDesc.enableValidation)
    {
        builder.request_validation_layers();
    }

    if(vkDesc.enableValidation && vkDesc.enableDebugUtils)
    {
        builder.use_default_debug_messenger();
    }

    auto instanceResult = builder.build();
    if(!instanceResult)
    {
        LogError("InstanceBuilder::build", instanceResult.error());
        return false;
    }
    m_instance = instanceResult.value();
    volkLoadInstance(m_instance.instance);

    std::vector<std::string> ownedDeviceExtensions;
    const auto addDeviceExtension = [&ownedDeviceExtensions](const std::string& extension) {
        if(std::find(ownedDeviceExtensions.begin(), ownedDeviceExtensions.end(), extension) ==
           ownedDeviceExtensions.end())
        {
            ownedDeviceExtensions.push_back(extension);
        }
    };

    if(m_wsi)
    {
        for(const std::string& extension : m_wsi->GetVulkanDeviceExtensions())
        {
            addDeviceExtension(extension);
        }
    }
    for(const std::string& extension : vkDesc.deviceExtensions)
    {
        addDeviceExtension(extension);
    }
    addDeviceExtension(VK_KHR_SWAPCHAIN_EXTENSION_NAME);

    std::vector<const char*> deviceExtensions;
    deviceExtensions.reserve(ownedDeviceExtensions.size());
    for(const std::string& extension : ownedDeviceExtensions)
    {
        deviceExtensions.push_back(extension.c_str());
    }

    vkb::PhysicalDeviceSelector selector(m_instance);
    selector.defer_surface_initialization()
        .allow_any_gpu_device_type()
        .add_required_extensions(deviceExtensions);

    auto physicalDeviceResult = selector.select();
    if(!physicalDeviceResult)
    {
        LogError("PhysicalDeviceSelector::select", physicalDeviceResult.error());
        return false;
    }
    m_physicalDevice = physicalDeviceResult.value();

    auto deviceResult = vkb::DeviceBuilder(m_physicalDevice).build();
    if(!deviceResult)
    {
        LogError("DeviceBuilder::build", deviceResult.error());
        return false;
    }
    m_device = deviceResult.value();
    volkLoadDevice(m_device.device);

    auto graphicsResult = m_device.get_queue_and_index(vkb::QueueType::graphics);
    if(!graphicsResult)
    {
        LogError("Device::get_queue_and_index(graphics)", graphicsResult.error());
        return false;
    }

    m_graphicsQueue = MakeRefCount<Queue>(graphicsResult->first, graphicsResult->second, QueueType::eGraphics);
    return true;
}

void Context::Destroy()
{
    m_graphicsQueue.reset();

    if(m_device.device != VK_NULL_HANDLE)
    {
        vkDeviceWaitIdle(m_device.device);
        vkb::destroy_device(m_device);
        m_device = vkb::Device{};
    }

    if(m_instance.instance != VK_NULL_HANDLE)
    {
        vkb::destroy_instance(m_instance);
        m_instance = vkb::Instance{};
    }

    m_physicalDevice = vkb::PhysicalDevice{};
}

ContextHandle CreateContextVK(const ContextDesc& desc)
{
    auto context = MakeRefCount<Context>(desc);
    if(!context->Initialize())
    {
        return nullptr;
    }
    return context;
}

}  // namespace spark::rhi::vk
