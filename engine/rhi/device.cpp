#include "device.h"

#include <string>

#include "graphics_pipeline.h"
#include "utils/log.h"
#include "vma.h"

namespace spark::rhi {

Device::Device()
    : m_framebufferAllocator(*this)
{
}

Device::~Device()
{
    UnregisterSwapchainImages();
    m_graphicsPipelines.clear();
    if(m_pipelineLayout != VK_NULL_HANDLE)
    {
        vkDestroyPipelineLayout(m_device, m_pipelineLayout, nullptr);
        m_pipelineLayout = VK_NULL_HANDLE;
    }
    if(m_allocator != nullptr)
    {
        vmaDestroyAllocator(m_allocator);
        m_allocator = nullptr;
    }
}

bool Device::SetContext(const Context& context)
{
    m_context        = &context;
    m_instance       = context.GetInstance();
    m_physicalDevice = context.GetPhysicalDevice();
    m_device         = context.GetDevice();
    m_queueInfo      = context.GetQueueInfo();

    m_oneShotPool.reset();
    m_oneShotPool =
        std::make_unique<CommandPool>(this, m_queueInfo.queueFamilyIndices[static_cast<size_t>(QueueType::Graphics)]);

    if(m_allocator != nullptr)
    {
        vmaDestroyAllocator(m_allocator);
        m_allocator = nullptr;
    }

    VmaAllocatorCreateInfo allocatorInfo{};
    allocatorInfo.physicalDevice   = m_physicalDevice;
    allocatorInfo.device           = m_device;
    allocatorInfo.instance         = m_instance;
    allocatorInfo.vulkanApiVersion = VK_API_VERSION_1_1;

    VmaVulkanFunctions vulkanFunctions{};
    const VkResult     importResult = vmaImportVulkanFunctionsFromVolk(&allocatorInfo, &vulkanFunctions);
    if(importResult != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaImportVulkanFunctionsFromVolk failed ({})", static_cast<int>(importResult));
        return false;
    }
    allocatorInfo.pVulkanFunctions = &vulkanFunctions;

    const VkResult result = vmaCreateAllocator(&allocatorInfo, &m_allocator);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaCreateAllocator failed ({})", static_cast<int>(result));
        m_allocator = nullptr;
        return false;
    }

    InitFrameContexts(2);
    return true;
}

BufferHandle Device::CreateBuffer(const BufferInfo& bufferInfo, std::span<const std::byte> initialData)
{
    if(m_device == VK_NULL_HANDLE || m_allocator == nullptr || bufferInfo.size == 0 || bufferInfo.usage == 0
       || initialData.size() > bufferInfo.size
       || (bufferInfo.memoryType != BufferMemoryType::HostVisible && bufferInfo.memoryType != BufferMemoryType::DeviceLocal))
    {
        SPARK_LOG_ERROR("Invalid buffer request.");
        return {};
    }

    const bool               deviceLocal = bufferInfo.memoryType == BufferMemoryType::DeviceLocal;
    const VkBufferCreateInfo bufferCreateInfo{
        .sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size        = bufferInfo.size,
        .usage       = deviceLocal ? bufferInfo.usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT : bufferInfo.usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    VmaAllocationCreateInfo allocationInfo{};
    if(deviceLocal)
    {
        allocationInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    }
    else
    {
        allocationInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocationInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
    }

    VkBuffer      buffer     = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    VkResult result = vmaCreateBuffer(m_allocator, &bufferCreateInfo, &allocationInfo, &buffer, &allocation, nullptr);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaCreateBuffer failed ({})", static_cast<int>(result));
        return {};
    }

    BufferHandle created(new Buffer(m_allocator, buffer, allocation, bufferInfo.size));
    if(initialData.empty())
        return created;

    if(!deviceLocal)
    {
        result = vmaCopyMemoryToAllocation(m_allocator, initialData.data(), allocation, 0, initialData.size());
        if(result != VK_SUCCESS)
            SPARK_LOG_ERROR("vmaCopyMemoryToAllocation failed ({})", static_cast<int>(result));
        return result == VK_SUCCESS ? created : BufferHandle{};
    }

    BufferHandle staging = CreateBuffer(
        BufferInfo{
            .size       = initialData.size(),
            .usage      = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            .memoryType = BufferMemoryType::HostVisible,
        },
        initialData);
    auto        cmd   = RequestOneShotCommandBuffer();
    FenceHandle fence = CreateFence();
    if(!staging || !cmd || !fence || !cmd->CopyBuffer(*staging, *created, 0, 0, initialData.size())
       || !cmd->BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                              VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT, *created, 0, VK_WHOLE_SIZE)
       || !SubmitOnce(cmd, fence))
    {
        SPARK_LOG_ERROR("Failed to stage initial data into device-local buffer.");
        return {};
    }

    if(!fence->WaitFence())
    {
        SPARK_LOG_ERROR("Failed to wait for staged buffer copy.");
        WaitIdle();
        return {};
    }

    return created;
}

void Device::InitFrameContexts(uint32_t frameContextCount)
{
    m_frameContexts.clear();
    for(uint32_t frameContextIndex = 0; frameContextIndex < frameContextCount; ++frameContextIndex)
    {
        m_frameContexts.emplace_back(std::make_unique<FrameContext>(this, frameContextIndex));
    }
}

bool Device::NextFrameContext()
{
    m_frameContextIndex++;
    if(m_frameContextIndex >= m_frameContexts.size())
    {
        m_frameContextIndex = 0;
    }

    FrameContext& frame = GetFrameContext();
    frame.ready         = frame.Begin();
    return frame.ready;
}

SemaphoreHandle Device::RequestSemaphore(VkSemaphoreTypeKHR semaphoreType)
{
    if(semaphoreType != VK_SEMAPHORE_TYPE_BINARY_KHR)
        return nullptr;
    return MakeHandle<Semaphore>(m_device, semaphoreType);
}

VkQueue Device::GetPresentQueue() const
{
    const uint32_t graphicsIndex = static_cast<uint32_t>(QueueType::Graphics);
    if((m_queueInfo.presentableQueueMask & (1U << graphicsIndex)) == 0)
        return VK_NULL_HANDLE;
    return m_queueInfo.queues[graphicsIndex];
}

SemaphoreHandle Device::GetRenderAcquireSemaphore()
{
    return GetFrameContext().renderAcquireSemaphore;
}

bool Device::HasActiveSwapchainFrame() const
{
    return GetFrameContext().acquirePending;
}

bool Device::RegisterSwapchainImages(std::span<const VkImage>      images,
                                     VkExtent2D                    extent,
                                     VkFormat                      format,
                                     VkSurfaceTransformFlagBitsKHR transform,
                                     VkImageUsageFlags             usage)
{
    SPARK_ASSERT(m_swapchainImages.empty());
    if(images.empty() || extent.width == 0 || extent.height == 0 || format == VK_FORMAT_UNDEFINED
       || (usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0)
        return false;

    const ImageInfo imageInfo{
        .format    = format,
        .extent    = extent,
        .transform = transform,
        .usage     = usage,
    };

    std::vector<ImageHandle> swapchainImages;
    swapchainImages.reserve(images.size());
    for(auto image : images)
    {
        auto backBuffer = MakeHandle<Image>(m_device, image, imageInfo);
        if(!backBuffer->IsValid())
        {
            SPARK_LOG_ERROR("Failed to create swapchain image wrapper.");
            return false;
        }
        swapchainImages.push_back(std::move(backBuffer));
    }
    m_swapchainImages = std::move(swapchainImages);
    return true;
}

void Device::UnregisterSwapchainImages()
{
    for(auto& frame : m_frameContexts)
    {
        frame->swapchainImageIndex = UINT32_MAX;
        frame->swapchainImageView  = nullptr;
        frame->acquirePending      = false;
        frame->renderFinishedSemaphore.Reset();
    }
    m_framebufferAllocator.Clear();
    m_swapchainImages.clear();
}

void Device::SetSwapchainImageIndex(uint32_t index)
{
    auto& frame = GetFrameContext();
    SPARK_ASSERT(index < m_swapchainImages.size());
    SPARK_ASSERT(frame.renderAcquireSemaphore && frame.renderAcquireSemaphore->IsValid());
    SPARK_ASSERT(frame.swapchainImageView == nullptr && !frame.acquirePending && !frame.renderFinishedSemaphore);
    frame.swapchainImageIndex = index;
    frame.swapchainImageView  = &m_swapchainImages[index]->GetView();
    frame.acquirePending      = true;
    ++m_frameId;
}

void Device::SetRenderFinishedSemaphore(SemaphoreHandle renderFinishedSemaphore)
{
    auto& frame = GetFrameContext();
    SPARK_ASSERT(renderFinishedSemaphore && renderFinishedSemaphore->IsValid());
    SPARK_ASSERT(!frame.renderFinishedSemaphore);
    frame.renderFinishedSemaphore = std::move(renderFinishedSemaphore);
}

bool Device::DrainPendingAcquire()
{
    auto& frame = GetFrameContext();
    if(!frame.acquirePending || !frame.renderAcquireSemaphore || !frame.renderAcquireSemaphore->IsValid())
        return true;

    VkQueue graphicsQueue = m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)];
    if(graphicsQueue == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("Graphics queue is not available for acquire drain.");
        return false;
    }

    VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkSubmitInfo         submitInfo{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores    = &frame.renderAcquireSemaphore->GetSemaphore();
    submitInfo.pWaitDstStageMask  = &stage;
    const VkResult result         = vkQueueSubmit(graphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed while draining acquire semaphore ({})", static_cast<int>(result));
        return false;
    }

    frame.acquirePending = false;
    return true;
}

void Device::WaitIdle()
{
    VkQueue graphicsQueue = m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)];
    if(graphicsQueue != VK_NULL_HANDLE && vkQueueWaitIdle(graphicsQueue) != VK_SUCCESS)
        SPARK_LOG_ERROR("vkQueueWaitIdle failed.");
    if(vkDeviceWaitIdle(m_device) != VK_SUCCESS)
        SPARK_LOG_ERROR("vkDeviceWaitIdle failed.");
}

const ImageView& Device::GetSwapchainImageView() const
{
    const ImageView* view = GetFrameContext().swapchainImageView;
    SPARK_ASSERT(view != nullptr);
    return *view;
}

RenderPassInfo Device::GetSwapchainRenderPassInfo(SwapchainRenderPassType type) const
{
    SPARK_ASSERT(type == SwapchainRenderPassType::ColorOnly && HasActiveSwapchainFrame());
    RenderPassInfo info{};
    info.colorAttachments[0]      = &GetSwapchainImageView();
    info.colorAttachmentCount     = 1;
    info.colorAttachmentClearMask = 1;
    info.colorAttachmentStoreMask = 1;
    info.renderArea.extent        = info.colorAttachments[0]->GetImage().GetExtent();
    return info;
}

const RenderPass& Device::RequestRenderPass(const RenderPassInfo& renderPassInfo)
{
    const utils::Hash hash = RenderPass::CalculateHash(renderPassInfo);
    auto              it   = m_renderPasses.find(hash);
    if(it != m_renderPasses.end())
    {
        return *it->second;
    }

    auto renderPass = std::unique_ptr<RenderPass>(new RenderPass(hash, m_device, renderPassInfo));
    return *m_renderPasses.emplace(hash, std::move(renderPass)).first->second;
}

const Framebuffer& Device::RequestFramebuffer(const RenderPassInfo& renderPassInfo)
{
    return m_framebufferAllocator.RequestFramebuffer(renderPassInfo);
}

const GraphicsPipeline* Device::RequestGraphicsPipeline(const RenderPassInfo& renderPassInfo, const GraphicsPipelineInfo& pipelineInfo)
{
    const auto validSpirv = [](std::span<const uint32_t> spirv) { return spirv.size() >= 5 && spirv[0] == 0x07230203U; };
    if(m_device == VK_NULL_HANDLE || !validSpirv(pipelineInfo.vertexSpirv) || !validSpirv(pipelineInfo.fragmentSpirv)
       || pipelineInfo.vertexEntry.empty() || pipelineInfo.fragmentEntry.empty()
       || renderPassInfo.colorAttachmentCount != 1 || renderPassInfo.colorAttachments[0] == nullptr
       || renderPassInfo.depthStencilAttachment != nullptr || pipelineInfo.topology != VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)
    {
        SPARK_LOG_ERROR("Invalid graphics pipeline request.");
        return nullptr;
    }

    for(const VkVertexInputAttributeDescription& attribute : pipelineInfo.vertexAttributes)
    {
        bool hasBinding = false;
        for(const VkVertexInputBindingDescription& binding : pipelineInfo.vertexBindings)
            hasBinding = hasBinding || binding.binding == attribute.binding;
        if(!hasBinding)
        {
            SPARK_LOG_ERROR("Vertex attribute references an undefined binding.");
            return nullptr;
        }
    }

    const VkFormat colorAttachmentFormat = renderPassInfo.colorAttachments[0]->GetImage().GetFormat();
    if(colorAttachmentFormat == VK_FORMAT_UNDEFINED)
    {
        SPARK_LOG_ERROR("Invalid color attachment format for graphics pipeline.");
        return nullptr;
    }

    const utils::Hash hash = GraphicsPipeline::CalculateGraphicsPipelineHash(renderPassInfo, pipelineInfo);
    const auto        it   = m_graphicsPipelines.find(hash);
    if(it != m_graphicsPipelines.end())
        return it->second.get();

    if(m_pipelineLayout == VK_NULL_HANDLE)
    {
        const VkPipelineLayoutCreateInfo layoutInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        const VkResult result = vkCreatePipelineLayout(m_device, &layoutInfo, nullptr, &m_pipelineLayout);
        if(result != VK_SUCCESS)
        {
            SPARK_LOG_ERROR("vkCreatePipelineLayout failed ({})", static_cast<int>(result));
            return nullptr;
        }
    }

    const RenderPass& renderPass = RequestRenderPass(renderPassInfo);
    if(renderPass.GetRenderPass() == VK_NULL_HANDLE)
        return nullptr;

    const VkShaderModuleCreateInfo vertexModuleInfo{
        .sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = pipelineInfo.vertexSpirv.size() * sizeof(uint32_t),
        .pCode    = pipelineInfo.vertexSpirv.data(),
    };
    VkShaderModule vertexModule = VK_NULL_HANDLE;
    VkResult       result       = vkCreateShaderModule(m_device, &vertexModuleInfo, nullptr, &vertexModule);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateShaderModule failed for vertex shader ({})", static_cast<int>(result));
        return nullptr;
    }

    const VkShaderModuleCreateInfo fragmentModuleInfo{
        .sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = pipelineInfo.fragmentSpirv.size() * sizeof(uint32_t),
        .pCode    = pipelineInfo.fragmentSpirv.data(),
    };
    VkShaderModule fragmentModule = VK_NULL_HANDLE;
    result                        = vkCreateShaderModule(m_device, &fragmentModuleInfo, nullptr, &fragmentModule);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateShaderModule failed for fragment shader ({})", static_cast<int>(result));
        vkDestroyShaderModule(m_device, vertexModule, nullptr);
        return nullptr;
    }

    const std::string                     vertexEntry(pipelineInfo.vertexEntry);
    const std::string                     fragmentEntry(pipelineInfo.fragmentEntry);
    const VkPipelineShaderStageCreateInfo shaderStages[2]{
        {.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage  = VK_SHADER_STAGE_VERTEX_BIT,
         .module = vertexModule,
         .pName  = vertexEntry.c_str()},
        {.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage  = VK_SHADER_STAGE_FRAGMENT_BIT,
         .module = fragmentModule,
         .pName  = fragmentEntry.c_str()},
    };
    const VkPipelineVertexInputStateCreateInfo vertexInputInfo{
        .sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount   = static_cast<uint32_t>(pipelineInfo.vertexBindings.size()),
        .pVertexBindingDescriptions      = pipelineInfo.vertexBindings.data(),
        .vertexAttributeDescriptionCount = static_cast<uint32_t>(pipelineInfo.vertexAttributes.size()),
        .pVertexAttributeDescriptions    = pipelineInfo.vertexAttributes.data(),
    };
    const VkPipelineInputAssemblyStateCreateInfo inputAssemblyInfo{
        .sType                  = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology               = pipelineInfo.topology,
        .primitiveRestartEnable = VK_FALSE,
    };
    const VkPipelineViewportStateCreateInfo viewportInfo{
        .sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount  = 1,
    };
    const VkPipelineRasterizationStateCreateInfo rasterizationInfo{
        .sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode    = pipelineInfo.cullMode,
        .frontFace   = pipelineInfo.frontFace,
        .lineWidth   = 1.0F,
    };
    const VkPipelineMultisampleStateCreateInfo multisampleInfo{
        .sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    const VkPipelineDepthStencilStateCreateInfo depthStencilInfo{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
    };
    const VkPipelineColorBlendAttachmentState blendAttachment{
        .blendEnable = VK_FALSE,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    const VkPipelineColorBlendStateCreateInfo colorBlendInfo{
        .sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments    = &blendAttachment,
    };
    const VkDynamicState                   dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    const VkPipelineDynamicStateCreateInfo dynamicStateInfo{
        .sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates    = dynamicStates,
    };

    const VkGraphicsPipelineCreateInfo pipelineCreateInfo{
        .sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount          = 2,
        .pStages             = shaderStages,
        .pVertexInputState   = &vertexInputInfo,
        .pInputAssemblyState = &inputAssemblyInfo,
        .pViewportState      = &viewportInfo,
        .pRasterizationState = &rasterizationInfo,
        .pMultisampleState   = &multisampleInfo,
        .pDepthStencilState  = &depthStencilInfo,
        .pColorBlendState    = &colorBlendInfo,
        .pDynamicState       = &dynamicStateInfo,
        .layout              = m_pipelineLayout,
        .renderPass          = renderPass.GetRenderPass(),
        .subpass             = 0,
    };

    VkPipeline pipeline = VK_NULL_HANDLE;
    result = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipelineCreateInfo, nullptr, &pipeline);
    vkDestroyShaderModule(m_device, vertexModule, nullptr);
    vkDestroyShaderModule(m_device, fragmentModule, nullptr);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateGraphicsPipelines failed ({})", static_cast<int>(result));
        return nullptr;
    }

    auto newPipeline = std::unique_ptr<GraphicsPipeline>(new GraphicsPipeline(this, pipeline, colorAttachmentFormat));
    const GraphicsPipeline* created = newPipeline.get();
    m_graphicsPipelines.emplace(hash, std::move(newPipeline));
    return created;
}

CommandBufferHandle Device::RequestCommandBuffer(CommandBufferType commandBufferType)
{
    if(!GetFrameContext().ready || commandBufferType != CommandBufferType::Generic)
        return nullptr;

    auto& pool   = GetFrameContext().commandPools[static_cast<size_t>(QueueType::Graphics)];
    auto  handle = pool.RequestCommandBuffer();
    if(!handle || !handle->Begin())
        return nullptr;

    handle->SetFrameId(m_frameId);
    return handle;
}

CommandBufferHandle Device::RequestOneShotCommandBuffer()
{
    if(!m_oneShotPool)
        return nullptr;

    auto handle = m_oneShotPool->RequestCommandBuffer();
    if(!handle || !handle->Begin())
        return nullptr;
    return handle;
}

FenceHandle Device::CreateFence()
{
    return MakeHandle<Fence>(m_device);
}

bool Device::SubmitOnce(CommandBufferHandle& cmd, const FenceHandle& fence)
{
    if(!cmd || cmd->GetDevice() != this || cmd->IsRenderPassOpen() || !fence || !fence->IsValid()
       || m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)] == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("Invalid one-shot submission request.");
        return false;
    }
    if(!cmd->End())
        return false;

    const VkCommandBuffer commandBuffer = cmd->GetCommandBuffer();
    const VkSubmitInfo    submitInfo{
        .sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers    = &commandBuffer,
    };
    if(vkQueueSubmit(m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)], 1, &submitInfo, fence->GetFence()) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed for one-shot submission.");
        return false;
    }

    cmd.Reset();
    return true;
}

bool Device::Submit(CommandBufferHandle& cmd)
{
    auto& frameContext = GetFrameContext();
    if(!cmd || cmd->GetDevice() != this || cmd->GetFrameId() != m_frameId || cmd->IsRenderPassOpen()
       || cmd->GetSwapchainStageFlags() == 0 || !frameContext.acquirePending || !frameContext.renderAcquireSemaphore
       || !frameContext.renderAcquireSemaphore->IsValid() || !frameContext.renderFinishedSemaphore
       || !frameContext.renderFinishedSemaphore->IsValid())
        return false;

    if(!cmd->End())
        return false;

    if(!frameContext.fence || !frameContext.fence->IsValid())
    {
        SPARK_LOG_ERROR("Frame fence is not initialized.");
        return false;
    }

    const VkPipelineStageFlags stage = cmd->GetSwapchainStageFlags();
    VkSubmitInfo               info{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO};
    info.waitSemaphoreCount   = 1;
    info.pWaitSemaphores      = &frameContext.renderAcquireSemaphore->GetSemaphore();
    info.pWaitDstStageMask    = &stage;
    info.commandBufferCount   = 1;
    info.pCommandBuffers      = &cmd->GetCommandBuffer();
    info.signalSemaphoreCount = 1;
    info.pSignalSemaphores    = &frameContext.renderFinishedSemaphore->GetSemaphore();
    if(vkQueueSubmit(m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)], 1, &info, frameContext.fence->GetFence()) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed.");
        return false;
    }

    frameContext.pending             = true;
    frameContext.acquirePending      = false;
    frameContext.swapchainImageIndex = UINT32_MAX;
    frameContext.swapchainImageView  = nullptr;
    frameContext.renderFinishedSemaphore.Reset();
    cmd.Reset();
    return true;
}

Device::FrameContext::FrameContext(Device* device, uint32_t frameContextIndex)
    : device(*device)
    , frameContextIndex(frameContextIndex)
    , commandPools{CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Graphics)]),
                   CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Compute)]),
                   CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Transfer)])}
    , fence(MakeHandle<Fence>(device->GetDevice()))
    , renderAcquireSemaphore(device->RequestSemaphore(VK_SEMAPHORE_TYPE_BINARY_KHR))
{
}

Device::FrameContext::~FrameContext()
{
    if(pending && fence && !fence->WaitFence())
        SPARK_LOG_ERROR("Failed to wait for frame fence during cleanup.");
}

bool Device::FrameContext::Begin()
{
    if(!fence || !fence->IsValid())
        return false;

    if(pending)
    {
        if(!fence->WaitFence())
            return false;
        pending = false;
        if(!fence->ResetFence())
            return false;
    }
    acquirePending      = false;
    swapchainImageIndex = UINT32_MAX;
    swapchainImageView  = nullptr;
    renderFinishedSemaphore.Reset();
    return commandPools[static_cast<uint8_t>(QueueType::Graphics)].Reset();
}

Device::FrameContext& Device::GetFrameContext() const
{
    SPARK_ASSERT(m_frameContextIndex < m_frameContexts.size());
    SPARK_ASSERT(m_frameContexts[m_frameContextIndex]);
    return *m_frameContexts[m_frameContextIndex];
}

}  // namespace spark::rhi
