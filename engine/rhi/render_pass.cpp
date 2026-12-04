#include "render_pass.h"
#include "device.h"
#include "utils/log.h"

namespace spark::rhi {

VkAttachmentDescription RenderPass::DeriveAttachment(const RenderPassInfo& renderPassInfo)
{
    SPARK_ASSERT(renderPassInfo.numColorAttachments == 1 && renderPassInfo.colorAttachments[0] != nullptr);

    VkAttachmentDescription color{};
    color.format         = renderPassInfo.colorAttachments[0]->GetImage().GetFormat();
    color.samples        = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout    = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    return color;
}

utils::Hash RenderPass::CalculateHash(const RenderPassInfo& renderPassInfo)
{
    const VkAttachmentDescription color = DeriveAttachment(renderPassInfo);
    utils::Hasher                 hasher;
    hasher.U32(static_cast<uint32_t>(color.format));
    hasher.U32(static_cast<uint32_t>(color.samples));
    hasher.U32(static_cast<uint32_t>(color.loadOp));
    hasher.U32(static_cast<uint32_t>(color.storeOp));
    hasher.U32(static_cast<uint32_t>(color.stencilLoadOp));
    hasher.U32(static_cast<uint32_t>(color.stencilStoreOp));
    hasher.U32(static_cast<uint32_t>(color.initialLayout));
    hasher.U32(static_cast<uint32_t>(color.finalLayout));
    hasher.U32(renderPassInfo.clearAttachments);
    hasher.U32(renderPassInfo.loadAttachments);
    hasher.U32(renderPassInfo.storeAttachments);
    hasher.U32(2);
    return hasher.GetHash();
}

RenderPass::RenderPass(utils::Hash hash, VkDevice device, const RenderPassInfo& renderPassInfo)
    : utils::HashedObject(hash)
    , m_device(device)
{
    if(m_device == VK_NULL_HANDLE)
        return;

    const VkAttachmentDescription color = DeriveAttachment(renderPassInfo);

    VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription  subpass{};
    subpass.pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments    = &ref;

    VkSubpassDependency dependency{};
    dependency.srcSubpass    = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass    = 0;
    dependency.srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    pass.attachmentCount = 1;
    pass.pAttachments    = &color;
    pass.subpassCount    = 1;
    pass.pSubpasses      = &subpass;
    pass.dependencyCount = 1;
    pass.pDependencies   = &dependency;

    const VkResult result = vkCreateRenderPass(m_device, &pass, nullptr, &m_renderPass);
    if(result != VK_SUCCESS)
        SPARK_LOG_ERROR("vkCreateRenderPass failed ({})", static_cast<int>(result));
}

RenderPass::~RenderPass()
{
    if(m_device != VK_NULL_HANDLE && m_renderPass != VK_NULL_HANDLE)
        vkDestroyRenderPass(m_device, m_renderPass, nullptr);
}

const RenderPass& RenderPass::Null()
{
    static const RenderPass nullRenderPass{0, VK_NULL_HANDLE, RenderPassInfo{}};
    return nullRenderPass;
}

Framebuffer::Framebuffer()
    : m_renderPass(RenderPass::Null())
{
}

Framebuffer::Framebuffer(VkDevice device, const RenderPass& renderPass, const RenderPassInfo& renderPassInfo)
    : m_device(device)
    , m_renderPass(renderPass)
    , m_info(renderPassInfo)
{
    const auto extent = renderPassInfo.colorAttachments[0]->GetImage().GetExtent();
    m_width           = extent.width;
    m_height          = extent.height;

    const auto              view = renderPassInfo.colorAttachments[0]->GetView();
    VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    info.renderPass      = renderPass.GetRenderPass();
    info.attachmentCount = 1;
    info.pAttachments    = &view;
    info.width           = m_width;
    info.height          = m_height;
    info.layers          = 1;

    const VkResult result = vkCreateFramebuffer(m_device, &info, nullptr, &m_framebuffer);
    if(result != VK_SUCCESS)
        SPARK_LOG_ERROR("vkCreateFramebuffer failed ({})", static_cast<int>(result));
}

Framebuffer::~Framebuffer()
{
    if(m_device != VK_NULL_HANDLE && m_framebuffer != VK_NULL_HANDLE)
        vkDestroyFramebuffer(m_device, m_framebuffer, nullptr);
}

const Framebuffer& Framebuffer::Null()
{
    static const Framebuffer nullFramebuffer;
    return nullFramebuffer;
}

FramebufferAllocator::FramebufferAllocator(Device& device)
    : m_device(device)
{
}

const Framebuffer& FramebufferAllocator::RequestFramebuffer(const RenderPassInfo& renderPassInfo)
{
    const RenderPass& renderPass = m_device.RequestRenderPass(renderPassInfo);
    if(renderPass.GetRenderPass() == VK_NULL_HANDLE)
        return Framebuffer::Null();

    const auto* attachment = renderPassInfo.colorAttachments[0];
    const auto  extent     = attachment->GetImage().GetExtent();
    for(const auto& cached : m_framebuffers)
    {
        if(&cached->GetCompatibleRenderPass() == &renderPass && cached->m_info.colorAttachments[0] == attachment
           && cached->GetWidth() == extent.width && cached->GetHeight() == extent.height)
        {
            return *cached;
        }
    }

    auto framebuffer = std::unique_ptr<Framebuffer>(new Framebuffer(m_device.GetDevice(), renderPass, renderPassInfo));
    if(framebuffer->GetFramebuffer() == VK_NULL_HANDLE)
        return Framebuffer::Null();
    m_framebuffers.push_back(std::move(framebuffer));
    return *m_framebuffers.back();
}

void FramebufferAllocator::Clear()
{
    m_framebuffers.clear();
}

}  // namespace spark::rhi
