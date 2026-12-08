#include "render_pass.h"
#include "device.h"
#include "utils/log.h"

namespace spark::rhi {

namespace {

bool HasDepthStencilOp(RenderPassDepthStencilOpFlags flags, RenderPassDepthStencilOps op)
{
    return (flags & static_cast<uint32_t>(op)) != 0;
}

}  // namespace

void RenderPass::DeriveAttachment(const RenderPassInfo&                                         renderPassInfo,
                                  std::array<VkAttachmentDescription, MaxColorAttachmentCount>& colorAttachments,
                                  VkAttachmentDescription&                                      depthStencilAttachment)
{
    const uint32_t colorCount = renderPassInfo.colorAttachmentCount;
    SPARK_ASSERT(colorCount > 0 && colorCount <= MaxColorAttachmentCount);
    SPARK_ASSERT((renderPassInfo.colorAttachmentClearMask & renderPassInfo.colorAttachmentLoadMask) == 0);
    const uint32_t validColorMask = colorCount == 32 ? UINT32_MAX : (1U << colorCount) - 1U;
    SPARK_ASSERT(((renderPassInfo.colorAttachmentClearMask | renderPassInfo.colorAttachmentLoadMask | renderPassInfo.colorAttachmentStoreMask)
                  & ~validColorMask)
                 == 0);

    for(uint32_t i = 0; i < colorCount; ++i)
    {
        SPARK_ASSERT(renderPassInfo.colorAttachments[i] != nullptr);
        const uint32_t bit  = 1U << i;
        const bool     load = (renderPassInfo.colorAttachmentLoadMask & bit) != 0;

        auto& attachment   = colorAttachments[i];
        attachment         = {};
        attachment.format  = renderPassInfo.colorAttachments[i]->GetImage().GetFormat();
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp  = (renderPassInfo.colorAttachmentClearMask & bit) != 0 ?
                                 VK_ATTACHMENT_LOAD_OP_CLEAR :
                                 (load ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        attachment.storeOp = (renderPassInfo.colorAttachmentStoreMask & bit) != 0 ? VK_ATTACHMENT_STORE_OP_STORE :
                                                                                    VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        // 当前 Image 只表示交换链图像；LOAD 需要保留 acquired image 的内容。
        attachment.initialLayout = load ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_UNDEFINED;
        attachment.finalLayout   = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    }
    for(uint32_t i = colorCount; i < MaxColorAttachmentCount; ++i)
        colorAttachments[i] = {};

    depthStencilAttachment                = {};
    depthStencilAttachment.samples        = VK_SAMPLE_COUNT_1_BIT;
    depthStencilAttachment.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    depthStencilAttachment.finalLayout    = VK_IMAGE_LAYOUT_UNDEFINED;
    depthStencilAttachment.loadOp         = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthStencilAttachment.storeOp        = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthStencilAttachment.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthStencilAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;

    if(renderPassInfo.depthStencilAttachment == nullptr)
        return;

    const auto flags = renderPassInfo.depthStencilOps;
    SPARK_ASSERT(!(HasDepthStencilOp(flags, RenderPassDepthStencilOps::Clear)
                   && HasDepthStencilOp(flags, RenderPassDepthStencilOps::Load)));

    constexpr VkImageLayout  depthStencilLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const VkAttachmentLoadOp loadOp =
        HasDepthStencilOp(flags, RenderPassDepthStencilOps::Clear) ?
            VK_ATTACHMENT_LOAD_OP_CLEAR :
            (HasDepthStencilOp(flags, RenderPassDepthStencilOps::Load) ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE);
    const VkAttachmentStoreOp storeOp = HasDepthStencilOp(flags, RenderPassDepthStencilOps::Store) ?
                                            VK_ATTACHMENT_STORE_OP_STORE :
                                            VK_ATTACHMENT_STORE_OP_DONT_CARE;

    depthStencilAttachment.format         = renderPassInfo.depthStencilAttachment->GetImage().GetFormat();
    depthStencilAttachment.loadOp         = loadOp;
    depthStencilAttachment.storeOp        = storeOp;
    depthStencilAttachment.stencilLoadOp  = loadOp;
    depthStencilAttachment.stencilStoreOp = storeOp;
    depthStencilAttachment.initialLayout = loadOp == VK_ATTACHMENT_LOAD_OP_LOAD ? depthStencilLayout : VK_IMAGE_LAYOUT_UNDEFINED;
    depthStencilAttachment.finalLayout = depthStencilLayout;
}

utils::Hash RenderPass::CalculateHash(const RenderPassInfo& renderPassInfo)
{
    std::array<VkAttachmentDescription, MaxColorAttachmentCount> colorAttachments{};
    VkAttachmentDescription                                      depthStencil{};
    DeriveAttachment(renderPassInfo, colorAttachments, depthStencil);

    utils::Hasher hasher;
    const auto    hashAttachment = [&hasher](const VkAttachmentDescription& attachment) {
        hasher.U32(static_cast<uint32_t>(attachment.format));
        hasher.U32(static_cast<uint32_t>(attachment.samples));
        hasher.U32(static_cast<uint32_t>(attachment.loadOp));
        hasher.U32(static_cast<uint32_t>(attachment.storeOp));
        hasher.U32(static_cast<uint32_t>(attachment.stencilLoadOp));
        hasher.U32(static_cast<uint32_t>(attachment.stencilStoreOp));
        hasher.U32(static_cast<uint32_t>(attachment.initialLayout));
        hasher.U32(static_cast<uint32_t>(attachment.finalLayout));
    };
    for(uint32_t i = 0; i < renderPassInfo.colorAttachmentCount; ++i)
        hashAttachment(colorAttachments[i]);
    const uint32_t hasDepthStencil = renderPassInfo.depthStencilAttachment != nullptr ? 1U : 0U;
    hasher.U32(hasDepthStencil);
    if(hasDepthStencil != 0)
        hashAttachment(depthStencil);
    hasher.U32(renderPassInfo.colorAttachmentCount);
    hasher.U32(renderPassInfo.colorAttachmentClearMask);
    hasher.U32(renderPassInfo.colorAttachmentLoadMask);
    hasher.U32(renderPassInfo.colorAttachmentStoreMask);
    hasher.U32(renderPassInfo.depthStencilOps);
    return hasher.GetHash();
}

RenderPass::RenderPass(Device& device, utils::Hash hash, const RenderPassInfo& renderPassInfo)
    : HashedObject(hash)
    , m_device(&device)
{
    if(device.GetDevice() == VK_NULL_HANDLE)
        return;

    std::array<VkAttachmentDescription, MaxColorAttachmentCount> colorAttachments{};
    VkAttachmentDescription                                      depthStencil{};
    DeriveAttachment(renderPassInfo, colorAttachments, depthStencil);

    const uint32_t          colorCount      = renderPassInfo.colorAttachmentCount;
    const bool              hasDepthStencil = renderPassInfo.depthStencilAttachment != nullptr;
    VkAttachmentDescription attachments[MaxColorAttachmentCount + 1]{};
    for(uint32_t i = 0; i < colorCount; ++i)
        attachments[i] = colorAttachments[i];
    if(hasDepthStencil)
        attachments[colorCount] = depthStencil;

    VkAttachmentReference colorReferences[MaxColorAttachmentCount]{};
    for(uint32_t i = 0; i < colorCount; ++i)
        colorReferences[i] = {.attachment = i, .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthStencilReference{
        .attachment = hasDepthStencil ? colorCount : VK_ATTACHMENT_UNUSED,
        .layout     = hasDepthStencil ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
    };

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint       = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount    = colorCount;
    subpass.pColorAttachments       = colorReferences;
    subpass.pDepthStencilAttachment = hasDepthStencil ? &depthStencilReference : nullptr;

    VkSubpassDependency dependency{};
    dependency.srcSubpass    = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass    = 0;
    dependency.srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    if(hasDepthStencil)
    {
        dependency.srcStageMask |= VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependency.dstStageMask |= VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependency.dstAccessMask |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    }

    VkRenderPassCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    createInfo.attachmentCount = colorCount + (hasDepthStencil ? 1U : 0U);
    createInfo.pAttachments    = attachments;
    createInfo.subpassCount    = 1;
    createInfo.pSubpasses      = &subpass;
    createInfo.dependencyCount = 1;
    createInfo.pDependencies   = &dependency;

    if(vkCreateRenderPass(m_device->GetDevice(), &createInfo, nullptr, &m_renderPass) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateRenderPass failed.");
    }
}

RenderPass::~RenderPass()
{
    if(m_device != nullptr && m_renderPass != VK_NULL_HANDLE)
    {
        vkDestroyRenderPass(m_device->GetDevice(), m_renderPass, nullptr);
    }
}

Framebuffer::Framebuffer(Device& device, const RenderPass& renderPass, const RenderPassInfo& renderPassInfo)
    : m_device(&device)
    , m_renderPass(renderPass)
    , m_renderPassInfo(renderPassInfo)
{
    if(renderPass.GetRenderPass() == VK_NULL_HANDLE)
        return;

    const uint32_t colorCount = renderPassInfo.colorAttachmentCount;
    const auto     extent     = renderPassInfo.colorAttachments[0]->GetImage().GetExtent();
    m_width                   = extent.width;
    m_height                  = extent.height;

    VkImageView views[MaxColorAttachmentCount + 1]{};
    for(uint32_t i = 0; i < colorCount; ++i)
        views[i] = renderPassInfo.colorAttachments[i]->GetView();
    uint32_t viewCount = colorCount;
    if(renderPassInfo.depthStencilAttachment != nullptr)
        views[viewCount++] = renderPassInfo.depthStencilAttachment->GetView();

    VkFramebufferCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    createInfo.renderPass      = renderPass.GetRenderPass();
    createInfo.attachmentCount = viewCount;
    createInfo.pAttachments    = views;
    createInfo.width           = m_width;
    createInfo.height          = m_height;
    createInfo.layers          = 1;

    if(vkCreateFramebuffer(m_device->GetDevice(), &createInfo, nullptr, &m_framebuffer) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateFramebuffer failed.");
    }
}

Framebuffer::~Framebuffer()
{
    if(m_device != nullptr && m_framebuffer != VK_NULL_HANDLE)
    {
        vkDestroyFramebuffer(m_device->GetDevice(), m_framebuffer, nullptr);
    }
}

FramebufferAllocator::FramebufferAllocator(Device& device)
    : m_device(device)
{
}

const Framebuffer& FramebufferAllocator::RequestFramebuffer(const RenderPassInfo& renderPassInfo)
{
    const RenderPass& renderPass = m_device.RequestRenderPass(renderPassInfo);

    const uint32_t colorCount = renderPassInfo.colorAttachmentCount;
    const auto     extent     = renderPassInfo.colorAttachments[0]->GetImage().GetExtent();
    for(const auto& framebuffer : m_framebuffers)
    {
        const RenderPassInfo& cached = framebuffer->GetRenderPassInfo();
        if(&framebuffer->GetCompatibleRenderPass() != &renderPass || cached.colorAttachmentCount != colorCount
           || cached.depthStencilAttachment != renderPassInfo.depthStencilAttachment
           || framebuffer->GetWidth() != extent.width || framebuffer->GetHeight() != extent.height)
        {
            continue;
        }

        bool sameAttachments = true;
        for(uint32_t i = 0; i < colorCount; ++i)
            sameAttachments = sameAttachments && cached.colorAttachments[i] == renderPassInfo.colorAttachments[i];
        if(sameAttachments)
            return *framebuffer;
    }

    auto framebuffer = std::unique_ptr<Framebuffer>(new Framebuffer(m_device, renderPass, renderPassInfo));
    m_framebuffers.push_back(std::move(framebuffer));
    return *m_framebuffers.back();
}

void FramebufferAllocator::Clear()
{
    m_framebuffers.clear();
}

}  // namespace spark::rhi
