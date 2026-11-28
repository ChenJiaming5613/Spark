#include "vk_context.h"

#include <cstdio>
#include <string>
#include <system_error>

namespace spark::rhi::vk {
namespace {

void LogError(const char* operation, const vkb::Error& error)
{
    fprintf(stderr, "[VulkanBootstrap] %s failed: %s (VkResult=%d)\n", operation, error.type.message().c_str(),
            static_cast<int>(error.vk_result));
    for(const std::string& reason : error.detailed_failure_reasons)
    {
        fprintf(stderr, "  %s\n", reason.c_str());
    }
}

void LogError(const char* operation, std::error_code error)
{
    fprintf(stderr, "[VulkanBootstrap] %s failed: %s\n", operation, error.message().c_str());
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

bool Context::InitializeInstance()
{
    if(volkInitialize() != VK_SUCCESS)
    {
        fprintf(stderr, "[VulkanBootstrap] volkInitialize failed\n");
        return false;
    }

    vkb::InstanceBuilder builder(vkGetInstanceProcAddr);
    builder.set_app_name(m_desc.appName).set_engine_name(m_desc.engineName).require_api_version(m_desc.apiVersion);
    if(m_desc.enableValidationLayers)
    {
        builder.request_validation_layers();
    }
    if(m_desc.useDebugMessenger)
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
    return true;
}

bool Context::InitializeDevice(void* surface)
{
    m_surface = reinterpret_cast<VkSurfaceKHR>(surface);

    vkb::PhysicalDeviceSelector selector(m_instance, m_surface);
    selector.allow_any_gpu_device_type();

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
    auto presentResult  = m_device.get_queue_and_index(vkb::QueueType::present);
    if(!graphicsResult)
    {
        LogError("Device::get_queue_and_index(graphics)", graphicsResult.error());
        return false;
    }
    if(!presentResult)
    {
        LogError("Device::get_queue_and_index(present)", presentResult.error());
        return false;
    }
    if(graphicsResult->second != presentResult->second)
    {
        fprintf(stderr, "[VulkanBootstrap] no combined graphics and present queue family\n");
        return false;
    }

    m_queue            = graphicsResult->first;
    m_queueFamilyIndex = graphicsResult->second;
    return true;
}

void Context::Destroy()
{
    if(m_device.device != VK_NULL_HANDLE)
    {
        vkDeviceWaitIdle(m_device.device);
    }

    if(m_device.device != VK_NULL_HANDLE)
    {
        vkb::destroy_device(m_device);
        m_device = vkb::Device{};
    }

    if(m_surface != VK_NULL_HANDLE && m_instance.instance != VK_NULL_HANDLE)
    {
        vkb::destroy_surface(m_instance, m_surface);
        m_surface = VK_NULL_HANDLE;
    }

    if(m_instance.instance != VK_NULL_HANDLE)
    {
        vkb::destroy_instance(m_instance);
        m_instance = vkb::Instance{};
    }

    m_queue            = VK_NULL_HANDLE;
    m_queueFamilyIndex = 0;
    m_physicalDevice   = vkb::PhysicalDevice{};
}

VkInstance Context::GetInstance() const
{
    return m_instance.instance;
}

VkDevice Context::GetDevice() const
{
    return m_device.device;
}

VkPhysicalDevice Context::GetPhysicalDevice() const
{
    return m_physicalDevice.physical_device;
}

VkQueue Context::GetQueue() const
{
    return m_queue;
}

uint32_t Context::GetQueueFamilyIndex() const
{
    return m_queueFamilyIndex;
}

}  // namespace spark::rhi::vk
