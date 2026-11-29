#include "rhi.h"
#include "vulkan/vk_context.h"
#include "vulkan/vk_device.h"

#include <utils/log.h>

namespace spark::rhi {

ContextHandle CreateContext(const ContextDesc& desc)
{
    switch(desc.api)
    {
        case GraphicsAPI::Vulkan:
            return vk::CreateContextVK(desc);
        case GraphicsAPI::D3D12:
            SPARK_LOG_ERROR("[RHI] D3D12 backend is not implemented yet");
            return {};
        case GraphicsAPI::Unknown:
        default:
            SPARK_LOG_ERROR("[RHI] invalid GraphicsAPI");
            return {};
    }
}

DeviceHandle CreateDevice(IContext& context)
{
    switch(context.GetGraphicsAPI())
    {
        case GraphicsAPI::Vulkan:
            return vk::CreateDeviceVK(context);
        default:
            SPARK_LOG_ERROR("[RHI] unsupported graphics API for device creation");
            return {};
    }
}

SwapChainHandle CreateSwapChain(IDevice& device, const SwapChainDesc& desc)
{
    switch(device.GetContext().GetGraphicsAPI())
    {
        case GraphicsAPI::Vulkan:
            return device.CreateSwapChain(desc);
        default:
            SPARK_LOG_ERROR("[RHI] unsupported graphics API for swapchain creation");
            return {};
    }
}

}  // namespace spark::rhi
