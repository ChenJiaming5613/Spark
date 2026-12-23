#include "gpu_profiler.h"

#include <cstring>
#include <new>
#include <vector>
#include <volk.h>

#include "base/log.h"
#include "command_buffer.h"
#include "device.h"

#if defined(SPARK_ENABLE_TRACY) && SPARK_ENABLE_TRACY
#define TRACY_VK_USE_SYMBOL_TABLE
#include <tracy/TracyVulkan.hpp>
#endif

namespace spark::rhi {

#if defined(SPARK_ENABLE_TRACY) && SPARK_ENABLE_TRACY

namespace {

bool SupportsGraphicsTimestamps(VkPhysicalDevice physicalDevice, uint32_t graphicsQueueFamily)
{
    if(physicalDevice == VK_NULL_HANDLE)
        return false;

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physicalDevice, &properties);
    if(!(properties.limits.timestampPeriod > 0.F))
        return false;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
    if(graphicsQueueFamily >= queueFamilyCount)
        return false;

    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilies.data());
    return queueFamilies[graphicsQueueFamily].timestampValidBits > 0;
}

}  // namespace

void Device::InitGpuProfiler()
{
    ShutdownGpuProfiler();

    if(m_instance == VK_NULL_HANDLE || m_physicalDevice == VK_NULL_HANDLE || m_device == VK_NULL_HANDLE)
        return;

    const size_t   graphicsIndex       = static_cast<size_t>(QueueType::Graphics);
    const VkQueue  graphicsQueue       = m_queueInfo.queues[graphicsIndex];
    const uint32_t graphicsQueueFamily = m_queueInfo.queueFamilyIndices[graphicsIndex];
    if(graphicsQueue == VK_NULL_HANDLE)
        return;

    if(!SupportsGraphicsTimestamps(m_physicalDevice, graphicsQueueFamily))
    {
        SPARK_LOG_WARN("[RHI] GPU timestamps are unsupported on the graphics queue; Tracy GPU profiling disabled.");
        return;
    }

    const VkCommandPoolCreateInfo poolInfo{
        .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags            = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = graphicsQueueFamily,
    };
    VkCommandPool pool = VK_NULL_HANDLE;
    if(vkCreateCommandPool(m_device, &poolInfo, nullptr, &pool) != VK_SUCCESS)
    {
        SPARK_LOG_WARN("[RHI] Failed to create temporary command pool for Tracy GPU profiler.");
        return;
    }

    const VkCommandBufferAllocateInfo allocInfo{
        .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool        = pool,
        .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if(vkAllocateCommandBuffers(m_device, &allocInfo, &cmd) != VK_SUCCESS)
    {
        SPARK_LOG_WARN("[RHI] Failed to allocate temporary command buffer for Tracy GPU profiler.");
        vkDestroyCommandPool(m_device, pool, nullptr);
        return;
    }

    TracyVkCtx ctx = TracyVkContext(m_instance, m_physicalDevice, m_device, graphicsQueue, cmd, vkGetInstanceProcAddr,
                                    vkGetDeviceProcAddr);
    vkDestroyCommandPool(m_device, pool, nullptr);

    if(ctx == nullptr)
    {
        SPARK_LOG_WARN("[RHI] TracyVkContext creation failed; Tracy GPU profiling disabled.");
        return;
    }

    constexpr char kContextName[] = "Vulkan Graphics";
    TracyVkContextName(ctx, kContextName, sizeof(kContextName) - 1);
    m_gpuProfilerCtx = ctx;
}

void Device::ShutdownGpuProfiler()
{
    if(m_gpuProfilerCtx != nullptr)
    {
        TracyVkDestroy(static_cast<TracyVkCtx>(m_gpuProfilerCtx));
        m_gpuProfilerCtx = nullptr;
    }
}

void Device::CollectGpuProfiler(CommandBuffer& cmd)
{
    if(m_gpuProfilerCtx == nullptr || cmd.GetCommandBuffer() == VK_NULL_HANDLE || cmd.HasError())
        return;

    if(cmd.IsRenderPassOpen())
    {
        SPARK_LOG_WARN("[RHI] CollectGpuProfiler must be called outside a render pass.");
        return;
    }

    TracyVkCollect(static_cast<TracyVkCtx>(m_gpuProfilerCtx), cmd.GetCommandBuffer());
}

GpuZoneScope::GpuZoneScope(Device& device, CommandBuffer& cmd, std::string_view name, std::source_location location)
{
    static_assert(sizeof(tracy::VkCtxScope) <= kStorageSize, "GpuZoneScope storage is too small for tracy::VkCtxScope");
    static_assert(alignof(tracy::VkCtxScope) <= kStorageAlign,
                  "GpuZoneScope storage alignment is insufficient for tracy::VkCtxScope");

    auto* ctx = static_cast<TracyVkCtx>(device.GetGpuProfilerContext());
    if(ctx == nullptr || cmd.GetCommandBuffer() == VK_NULL_HANDLE || cmd.HasError())
        return;

    const char* file = location.file_name();
    const char* func = location.function_name();
    ::new(static_cast<void*>(m_storage))
        tracy::VkCtxScope(ctx, static_cast<uint32_t>(location.line()), file, std::strlen(file), func, std::strlen(func),
                          name.data(), name.size(), cmd.GetCommandBuffer(), true);
    m_active = true;
}

GpuZoneScope::~GpuZoneScope()
{
    if(m_active)
    {
        std::launder(reinterpret_cast<tracy::VkCtxScope*>(m_storage))->~VkCtxScope();
        m_active = false;
    }
}

#else

void Device::InitGpuProfiler() {}

void Device::ShutdownGpuProfiler() {}

void Device::CollectGpuProfiler(CommandBuffer&) {}

GpuZoneScope::GpuZoneScope(Device&, CommandBuffer&, std::string_view, std::source_location) {}

GpuZoneScope::~GpuZoneScope() = default;

#endif

}  // namespace spark::rhi
