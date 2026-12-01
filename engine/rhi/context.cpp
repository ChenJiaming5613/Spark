#include "context.h"
#include "utils/log.h"

namespace spark::rhi {

QueueInfo::QueueInfo()
{
    for(uint8_t i = 0; i < static_cast<uint8_t>(QueueType::Count); ++i)
    {
        queues[i]             = VK_NULL_HANDLE;
        queueFamilyIndices[i] = VK_QUEUE_FAMILY_IGNORED;
    }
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

bool Context::InitDevice(const char* const* deviceExtensions, uint32_t deviceExtensionCount)
{
    DestroyDevice();

    if(!CreateDevice(deviceExtensions, deviceExtensionCount))
    {
        DestroyDevice();
        SPARK_LOG_ERROR("[RHI] Failed to create Vulkan device.");
        return false;
    }

    return true;
}

bool Context::CreateInstance(const char* const* instanceExtensions, uint32_t instanceExtensionCount)
{
    return false;
}

bool Context::CreateDevice(const char* const* deviceExtensions, uint32_t deviceExtensionCount)
{
    return false;
}


void Context::DestroyDevice() {}

void Context::DestroyInstance() {}

}  // namespace spark::rhi