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

BufferHandle Device::CreateBuffer(const BufferInfo& bufferInfo)
{
    if(m_device == VK_NULL_HANDLE || m_allocator == nullptr || bufferInfo.size == 0 || bufferInfo.usage == 0
       || (bufferInfo.memoryType != BufferMemoryType::HostVisible && bufferInfo.memoryType != BufferMemoryType::DeviceLocal))
    {
        SPARK_LOG_ERROR("Invalid buffer request.");
        return {};
    }

    const bool               hostVisible = bufferInfo.memoryType == BufferMemoryType::HostVisible;
    const VkBufferCreateInfo bufferCreateInfo{
        .sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size        = bufferInfo.size,
        .usage       = bufferInfo.usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    VmaAllocationCreateInfo allocationInfo{};
    if(hostVisible)
    {
        allocationInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocationInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
    }
    else
    {
        allocationInfo.usage         = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        allocationInfo.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    }

    VkBuffer      buffer     = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    if(vmaCreateBuffer(m_allocator, &bufferCreateInfo, &allocationInfo, &buffer, &allocation, nullptr) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaCreateBuffer failed.");
        return {};
    }

    return BufferHandle(new Buffer(m_allocator, buffer, allocation, bufferInfo.size, hostVisible));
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
    if(!frame.ready)
        return false;

    ++m_frameId;
    return true;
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
        frame->swapchainFrameState = SwapchainFrameState::Idle;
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
    SPARK_ASSERT(frame.swapchainImageView == nullptr && frame.swapchainFrameState == SwapchainFrameState::Idle
                 && !frame.renderFinishedSemaphore);
    frame.swapchainImageIndex = index;
    frame.swapchainImageView  = &m_swapchainImages[index]->GetView();
    frame.swapchainFrameState = SwapchainFrameState::AcquirePending;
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
    if(frame.swapchainFrameState != SwapchainFrameState::AcquirePending || !frame.renderAcquireSemaphore
       || !frame.renderAcquireSemaphore->IsValid())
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

    frame.swapchainFrameState = SwapchainFrameState::Idle;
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
    SPARK_ASSERT(type == SwapchainRenderPassType::ColorOnly
                 && GetFrameContext().swapchainFrameState == SwapchainFrameState::AcquirePending);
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

CommandBufferHandle Device::RequestCommandBuffer(CommandBufferType commandBufferType) const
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

FenceHandle Device::CreateFence()
{
    return MakeHandle<Fence>(m_device);
}

bool Device::EnqueueCommandBuffer(CommandBufferHandle& cmd)
{
    FrameContext& frame              = GetFrameContext();
    const bool    closedForSwapchain = frame.swapchainFrameState == SwapchainFrameState::GraphicsSubmitted
                                       || frame.swapchainFrameState == SwapchainFrameState::Presented;
    if(!frame.ready || closedForSwapchain || !cmd || cmd->m_device != this || cmd->m_frameId != m_frameId
       || !cmd->m_recording || cmd->m_renderPassOpen)
    {
        SPARK_LOG_ERROR("Invalid command buffer submission.");
        return false;
    }

    if(!cmd->End())
        return false;

    frame.pendingCommands.push_back(std::move(cmd));
    return true;
}

bool Device::Submit(CommandBufferHandle& cmd, FenceHandle* fence)
{
    if(fence != nullptr && *fence)
    {
        SPARK_LOG_ERROR("Submit completion fence handle must be empty.");
        return false;
    }

    if(!EnqueueCommandBuffer(cmd))
        return false;

    if(fence == nullptr)
        return true;

    return FlushGraphicsQueue(fence);
}

bool Device::FlushFrameSubmission()
{
    return FlushGraphicsQueue(nullptr);
}

bool Device::HasSubmittedSwapchainWork() const
{
    const SwapchainFrameState state = GetFrameContext().swapchainFrameState;
    return state == SwapchainFrameState::GraphicsSubmitted || state == SwapchainFrameState::Presented;
}

void Device::MarkSwapchainPresented() const
{
    FrameContext& frame = GetFrameContext();
    SPARK_ASSERT(frame.swapchainFrameState == SwapchainFrameState::GraphicsSubmitted);
    frame.swapchainFrameState = SwapchainFrameState::Presented;
}

bool Device::FlushGraphicsQueue(FenceHandle* completion)
{
    FrameContext& frame = GetFrameContext();
    if(frame.pendingCommands.empty())
        return true;

    const size_t commandCount    = frame.pendingCommands.size();
    size_t       backbufferCount = 0;
    for(const CommandBufferHandle& command : frame.pendingCommands)
    {
        if(command->GetSwapchainStageFlags() != 0)
            ++backbufferCount;
    }
    const bool hasBackbuffer = backbufferCount > 0;
    if(backbufferCount > 1 || (hasBackbuffer && frame.pendingCommands.back()->GetSwapchainStageFlags() == 0))
    {
        SPARK_LOG_ERROR("Backbuffer command buffer must be unique and last in the submission.");
        return false;
    }

    VkQueue graphicsQueue = m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)];
    if(graphicsQueue == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("Graphics queue is not available.");
        return false;
    }

    if(hasBackbuffer
       && (frame.swapchainFrameState != SwapchainFrameState::AcquirePending || !frame.renderAcquireSemaphore
           || !frame.renderAcquireSemaphore->IsValid() || !frame.renderFinishedSemaphore
           || !frame.renderFinishedSemaphore->IsValid()))
    {
        SPARK_LOG_ERROR("Swapchain synchronization is not available for submission.");
        return false;
    }

    const bool  usesFrameFence = completion == nullptr;
    FenceHandle earlyFence;
    VkFence     fence = VK_NULL_HANDLE;
    if(usesFrameFence)
    {
        if(!frame.fence || !frame.fence->IsValid() || frame.pending)
        {
            SPARK_LOG_ERROR("Frame fence is not available.");
            return false;
        }
        fence = frame.fence->GetFence();
    }
    else
    {
        earlyFence = CreateFence();
        if(!earlyFence || !earlyFence->IsValid())
            return false;
        frame.earlyFences.reserve(frame.earlyFences.size() + 1);
        fence = earlyFence->GetFence();
    }

    std::vector<VkCommandBuffer> commandBuffers;
    commandBuffers.reserve(commandCount);
    for(const CommandBufferHandle& command : frame.pendingCommands)
        commandBuffers.push_back(command->GetCommandBuffer());

    VkSubmitInfo         submitInfos[2]{};
    uint32_t             submitCount     = 0;
    VkPipelineStageFlags waitStage       = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphore          waitSemaphore   = VK_NULL_HANDLE;
    VkSemaphore          signalSemaphore = VK_NULL_HANDLE;
    if(!hasBackbuffer)
    {
        submitInfos[submitCount++] = VkSubmitInfo{
            .sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .commandBufferCount = static_cast<uint32_t>(commandCount),
            .pCommandBuffers    = commandBuffers.data(),
        };
    }
    else
    {
        waitStage                   = frame.pendingCommands.back()->GetSwapchainStageFlags();
        waitSemaphore               = frame.renderAcquireSemaphore->GetSemaphore();
        signalSemaphore             = frame.renderFinishedSemaphore->GetSemaphore();
        const uint32_t leadingCount = static_cast<uint32_t>(commandCount - 1);
        if(leadingCount > 0)
        {
            submitInfos[submitCount++] = VkSubmitInfo{
                .sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                .commandBufferCount = leadingCount,
                .pCommandBuffers    = commandBuffers.data(),
            };
        }
        submitInfos[submitCount++] = VkSubmitInfo{
            .sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .waitSemaphoreCount   = 1,
            .pWaitSemaphores      = &waitSemaphore,
            .pWaitDstStageMask    = &waitStage,
            .commandBufferCount   = 1,
            .pCommandBuffers      = &commandBuffers.back(),
            .signalSemaphoreCount = 1,
            .pSignalSemaphores    = &signalSemaphore,
        };
    }

    const VkResult result = vkQueueSubmit(graphicsQueue, submitCount, submitInfos, fence);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed ({})", static_cast<int>(result));
        return false;
    }

    if(usesFrameFence)
    {
        frame.pending = true;
    }
    else
    {
        frame.earlyFences.push_back(earlyFence);
        *completion = earlyFence;
    }

    if(hasBackbuffer)
    {
        frame.swapchainFrameState = SwapchainFrameState::GraphicsSubmitted;
        frame.swapchainImageIndex = UINT32_MAX;
        frame.swapchainImageView  = nullptr;
        frame.renderFinishedSemaphore.Reset();
    }

    frame.pendingCommands.clear();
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
    for(const FenceHandle& earlyFence : earlyFences)
    {
        if(earlyFence && !earlyFence->WaitFence())
            SPARK_LOG_ERROR("Failed to wait for submission fence during cleanup.");
    }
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

    for(const FenceHandle& earlyFence : earlyFences)
    {
        if(!earlyFence || !earlyFence->WaitFence())
            return false;
    }
    earlyFences.clear();
    pendingCommands.clear();

    swapchainFrameState = SwapchainFrameState::Idle;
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
