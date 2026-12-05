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
    : HashedObject(hash)
    , m_device(device)
{
    if(m_device == VK_NULL_HANDLE)
        return;

    const VkAttachmentDescription color = DeriveAttachment(renderPassInfo);

    VkAttachmentReference attachmentReference{.attachment = 0, .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription  subpass{};
    subpass.pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments    = &attachmentReference;

    VkSubpassDependency dependency{};
    dependency.srcSubpass    = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass    = 0;
    dependency.srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    createInfo.attachmentCount = 1;
    createInfo.pAttachments    = &color;
    createInfo.subpassCount    = 1;
    createInfo.pSubpasses      = &subpass;
    createInfo.dependencyCount = 1;
    createInfo.pDependencies   = &dependency;

    if(vkCreateRenderPass(m_device, &createInfo, nullptr, &m_renderPass) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateRenderPass failed.");
    }
}

RenderPass::~RenderPass()
{
    if(m_device != VK_NULL_HANDLE && m_renderPass != VK_NULL_HANDLE)
    {
        vkDestroyRenderPass(m_device, m_renderPass, nullptr);
    }
}

Framebuffer::Framebuffer(VkDevice device, const RenderPass& renderPass, const RenderPassInfo& renderPassInfo)
    : m_device(device)
    , m_renderPass(renderPass)
    , m_renderPassInfo(renderPassInfo)
{
    if(renderPass.GetRenderPass() == VK_NULL_HANDLE)
        return;

    const auto extent = renderPassInfo.colorAttachments[0]->GetImage().GetExtent();
    m_width           = extent.width;
    m_height          = extent.height;

    const auto              view = renderPassInfo.colorAttachments[0]->GetView();
    VkFramebufferCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    createInfo.renderPass      = renderPass.GetRenderPass();
    createInfo.attachmentCount = 1;
    createInfo.pAttachments    = &view;
    createInfo.width           = m_width;
    createInfo.height          = m_height;
    createInfo.layers          = 1;

    if(vkCreateFramebuffer(m_device, &createInfo, nullptr, &m_framebuffer) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateFramebuffer failed.");
    }
}

Framebuffer::~Framebuffer()
{
    if(m_device != VK_NULL_HANDLE && m_framebuffer != VK_NULL_HANDLE)
    {
        vkDestroyFramebuffer(m_device, m_framebuffer, nullptr);
    }
}

FramebufferAllocator::FramebufferAllocator(Device& device)
    : m_device(device)
{
}

const Framebuffer& FramebufferAllocator::RequestFramebuffer(const RenderPassInfo& renderPassInfo)
{
    const RenderPass& renderPass = m_device.RequestRenderPass(renderPassInfo);

    const auto* attachment = renderPassInfo.colorAttachments[0];
    const auto  extent     = attachment->GetImage().GetExtent();
    for(const auto& framebuffer : m_framebuffers)
    {
        if(&framebuffer->GetCompatibleRenderPass() == &renderPass && framebuffer->m_renderPassInfo.colorAttachments[0] == attachment
           && framebuffer->GetWidth() == extent.width && framebuffer->GetHeight() == extent.height)
        {
            return *framebuffer;
        }
    }

    auto framebuffer = std::unique_ptr<Framebuffer>(new Framebuffer(m_device.GetDevice(), renderPass, renderPassInfo));
    m_framebuffers.push_back(std::move(framebuffer));
    return *m_framebuffers.back();
}

void FramebufferAllocator::Clear()
{
    m_framebuffers.clear();
}

}  // namespace spark::rhi
