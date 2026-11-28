#include "rhi.h"
#include "vulkan/vk_context.h"
#include "vulkan/vk_device.h"
#include "vulkan/vk_swapchain.h"

#include <utils/log.h>

namespace spark::rhi {

ContextHandle CreateContext(const ContextDesc& desc)
{
    switch(desc.api)
    {
        case GraphicsAPI::eVulkan:
            return vk::CreateContextVK(desc);
        case GraphicsAPI::eD3D12:
            SPARK_LOG_ERROR("[RHI] D3D12 backend is not implemented yet");
            return nullptr;
        case GraphicsAPI::eUnknown:
        default:
            SPARK_LOG_ERROR("[RHI] invalid GraphicsAPI");
            return nullptr;
    }
}

DeviceHandle CreateDevice(const ContextHandle& context)
{
    if(!context)
    {
        return nullptr;
    }

    switch(context->GetGraphicsAPI())
    {
        case GraphicsAPI::eVulkan:
            return vk::CreateDeviceVK(context);
        default:
            SPARK_LOG_ERROR("[RHI] unsupported graphics API for device creation");
            return nullptr;
    }
}

SwapChainHandle CreateSwapChain(const DeviceHandle& device, const SwapChainDesc& desc)
{
    if(!device)
    {
        return nullptr;
    }

    switch(device->GetContext().GetGraphicsAPI())
    {
        case GraphicsAPI::eVulkan:
            return device->CreateSwapChain(desc);
        default:
            SPARK_LOG_ERROR("[RHI] unsupported graphics API for swapchain creation");
            return nullptr;
    }
}

}  // namespace spark::rhi
