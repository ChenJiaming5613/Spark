#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include <volk.h>
#include "utils/hash.h"

namespace spark::rhi {

constexpr uint32_t MaxColorAttachmentCount = 8;

enum class RenderPassDepthStencilOps : std::uint8_t
{
    Clear = 1U << 0U,
    Load  = 1U << 1U,
    Store = 1U << 2U,
};
using RenderPassDepthStencilOpFlags = uint32_t;

class Device;
class ImageView;

struct RenderPassInfo
{
    std::array<const ImageView*, MaxColorAttachmentCount>  colorAttachments{};
    const ImageView*                                       depthStencilAttachment   = nullptr;
    uint32_t                                               colorAttachmentCount     = 0;
    uint32_t                                               colorAttachmentClearMask = 0;
    uint32_t                                               colorAttachmentLoadMask  = 0;
    uint32_t                                               colorAttachmentStoreMask = 0;
    RenderPassDepthStencilOpFlags                          depthStencilOps          = 0;
    VkRect2D                                               renderArea{};
    std::array<VkClearColorValue, MaxColorAttachmentCount> clearColorValue{};
    VkClearDepthStencilValue                               clearDepthStencilValue = {};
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

    static utils::Hash CalculateHash(const RenderPassInfo& renderPassInfo);

private:
    friend class Device;

    RenderPass(utils::Hash hash, VkDevice device, const RenderPassInfo& renderPassInfo);
    static void DeriveAttachment(const RenderPassInfo&                                         renderPassInfo,
                                 std::array<VkAttachmentDescription, MaxColorAttachmentCount>& colorAttachments,
                                 VkAttachmentDescription&                                      depthStencilAttachment);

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

    VkFramebuffer         GetFramebuffer() const { return m_framebuffer; }
    const RenderPass&     GetCompatibleRenderPass() const { return m_renderPass; }
    const RenderPassInfo& GetRenderPassInfo() const { return m_renderPassInfo; }
    uint32_t              GetWidth() const { return m_width; }
    uint32_t              GetHeight() const { return m_height; }

private:
    friend class FramebufferAllocator;

    Framebuffer(VkDevice device, const RenderPass& renderPass, const RenderPassInfo& renderPassInfo);

    VkDevice          m_device      = VK_NULL_HANDLE;
    VkFramebuffer     m_framebuffer = VK_NULL_HANDLE;
    const RenderPass& m_renderPass;
    RenderPassInfo    m_renderPassInfo;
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
