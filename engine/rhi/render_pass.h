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

    RenderPass(Device& device, utils::Hash hash, const RenderPassInfo& renderPassInfo);
    static void DeriveAttachment(const RenderPassInfo&                                         renderPassInfo,
                                 std::array<VkAttachmentDescription, MaxColorAttachmentCount>& colorAttachments,
                                 VkAttachmentDescription&                                      depthStencilAttachment);

    Device*      m_device     = nullptr;
    VkRenderPass m_renderPass = VK_NULL_HANDLE;
};

struct FramebufferKey
{
    utils::Hash                                   renderPassHash     = 0;
    uint32_t                                      width              = 0;
    uint32_t                                      height             = 0;
    uint32_t                                      colorCount         = 0;
    std::array<uint64_t, MaxColorAttachmentCount> colorViewIds       = {};
    uint64_t                                      depthStencilViewId = 0;

    bool operator==(const FramebufferKey&) const = default;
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
    const FramebufferKey& GetKey() const { return m_key; }

private:
    friend class FramebufferAllocator;

    Framebuffer(Device& device, const RenderPass& renderPass, const RenderPassInfo& renderPassInfo, const FramebufferKey& key);

    Device*           m_device      = nullptr;
    VkFramebuffer     m_framebuffer = VK_NULL_HANDLE;
    const RenderPass& m_renderPass;
    FramebufferKey    m_key;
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
