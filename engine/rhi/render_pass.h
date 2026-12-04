#pragma once

#include <array>
#include <memory>
#include <vector>
#include <volk.h>
#include "utils/hash.h"

namespace spark::rhi {

class Device;
class ImageView;

struct RenderPassInfo
{
    std::array<const ImageView*, 1>  colorAttachments{};
    uint32_t                         numColorAttachments = 0;
    uint32_t                         clearAttachments    = 0;
    uint32_t                         loadAttachments     = 0;
    uint32_t                         storeAttachments    = 0;
    VkRect2D                         renderArea{};
    std::array<VkClearColorValue, 1> clearColor{};
};

class RenderPass : public utils::HashedObject
{
public:
    RenderPass(const RenderPass&)            = delete;
    RenderPass& operator=(const RenderPass&) = delete;
    RenderPass(RenderPass&&)                 = delete;
    RenderPass& operator=(RenderPass&&)      = delete;
    ~RenderPass();

    VkRenderPass GetRenderPass() const { return m_renderPass; }

    static utils::Hash       CalculateHash(const RenderPassInfo& renderPassInfo);
    static const RenderPass& Null();

private:
    friend class Device;

    RenderPass(utils::Hash hash, VkDevice device, const RenderPassInfo& renderPassInfo);
    static VkAttachmentDescription DeriveAttachment(const RenderPassInfo& renderPassInfo);

    VkDevice     m_device     = VK_NULL_HANDLE;
    VkRenderPass m_renderPass = VK_NULL_HANDLE;
};

class Framebuffer
{
public:
    Framebuffer(const Framebuffer&)            = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;
    Framebuffer(Framebuffer&&)                 = delete;
    Framebuffer& operator=(Framebuffer&&)      = delete;
    ~Framebuffer();

    VkFramebuffer     GetFramebuffer() const { return m_framebuffer; }
    const RenderPass& GetCompatibleRenderPass() const { return m_renderPass; }
    uint32_t          GetWidth() const { return m_width; }
    uint32_t          GetHeight() const { return m_height; }

    static const Framebuffer& Null();

private:
    friend class FramebufferAllocator;

    Framebuffer();
    Framebuffer(VkDevice device, const RenderPass& renderPass, const RenderPassInfo& renderPassInfo);

    VkDevice          m_device      = VK_NULL_HANDLE;
    VkFramebuffer     m_framebuffer = VK_NULL_HANDLE;
    const RenderPass& m_renderPass;
    RenderPassInfo    m_info;
    uint32_t          m_width  = 0;
    uint32_t          m_height = 0;
};

class FramebufferAllocator
{
public:
    explicit FramebufferAllocator(Device& device);

    FramebufferAllocator(const FramebufferAllocator&)            = delete;
    FramebufferAllocator& operator=(const FramebufferAllocator&) = delete;

    const Framebuffer& RequestFramebuffer(const RenderPassInfo& renderPassInfo);
    void               Clear();

private:
    Device&                                   m_device;
    std::vector<std::unique_ptr<Framebuffer>> m_framebuffers;
};

}  // namespace spark::rhi
