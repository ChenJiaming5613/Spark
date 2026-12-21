#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <volk.h>
#include "base/intrusive.h"
#include "descriptor_set.h"
#include "render_pass.h"

namespace spark::rhi {

class Buffer;
class Device;
class GraphicsPipeline;
class Image;

enum class BackbufferRenderPassType
{
    ColorOnly,
    ColorDepth,
};

struct ImageBarrierInfo
{
    VkPipelineStageFlags    srcStageMask     = 0;
    VkAccessFlags           srcAccessMask    = 0;
    VkPipelineStageFlags    dstStageMask     = 0;
    VkAccessFlags           dstAccessMask    = 0;
    VkImageLayout           oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageLayout           newLayout        = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageSubresourceRange subresourceRange = {};
};

class CommandBuffer;
struct CommandBufferDeleter
{
    void operator()(CommandBuffer* cmd);
};

class CommandBuffer : public IntrusivePtrEnabled<CommandBuffer, CommandBufferDeleter, MultiThreadCounter>
{
public:
    bool Begin(VkCommandBufferUsageFlags flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    bool End();

    bool BeginRenderPass(const RenderPassInfo& renderPassInfo, VkSubpassContents subPassContents = VK_SUBPASS_CONTENTS_INLINE);
    void EndRenderPass();

    bool BindGraphicsPipeline(const GraphicsPipeline& pipeline);
    bool BindDescriptorSet(uint32_t set, const DescriptorSet& descriptorSet);
    bool BindDescriptorSet(uint32_t set, const DescriptorSet& descriptorSet, std::span<const uint32_t> dynamicOffsets);
    bool BindVertexBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset);
    bool BindVertexBuffers(uint32_t firstBinding, std::span<const Buffer* const> buffers, std::span<const VkDeviceSize> offsets);
    bool BindIndexBuffer(const Buffer& buffer, VkDeviceSize offset, VkIndexType indexType);

    bool SetViewportAndScissor(VkRect2D area);

    [[nodiscard]] bool PushConstants(VkShaderStageFlags stages, uint32_t offset, std::span<const std::byte> data);

    bool Draw(uint32_t vertexCount, uint32_t instanceCount = 1, uint32_t firstVertex = 0, uint32_t firstInstance = 0);
    bool DrawIndexed(uint32_t indexCount, uint32_t instanceCount = 1, uint32_t firstIndex = 0, int32_t vertexOffset = 0, uint32_t firstInstance = 0);

    bool CopyBuffer(const Buffer& src, const Buffer& dst, VkDeviceSize srcOffset, VkDeviceSize dstOffset, VkDeviceSize size);
    bool BufferBarrier(VkPipelineStageFlags srcStageMask,
                       VkAccessFlags        srcAccessMask,
                       VkPipelineStageFlags dstStageMask,
                       VkAccessFlags        dstAccessMask,
                       const Buffer&        buffer,
                       VkDeviceSize         offset,
                       VkDeviceSize         size);

    [[nodiscard]] bool ImageBarrier(const Image& image, const ImageBarrierInfo& info);
    [[nodiscard]] bool CopyBufferToImage(const Buffer& src, const Image& dst, VkImageLayout dstLayout, const VkBufferImageCopy& region);
    [[nodiscard]] bool CopyImageToBuffer(const Image& src, VkImageLayout srcLayout, const Buffer& dst, const VkBufferImageCopy& region);
    [[nodiscard]] bool BlitImage(const Image&       src,
                                 VkImageLayout      srcLayout,
                                 const Image&       dst,
                                 VkImageLayout      dstLayout,
                                 const VkImageBlit& region,
                                 VkFilter           filter);
    // Precondition: outside a render pass; mip 0 is in baseLevelLayout, mips 1..N-1 are UNDEFINED.
    // Postcondition: all mip levels (0..N-1) are in VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL.
    [[nodiscard]] bool GenerateMipmaps(const Image& image, VkImageLayout baseLevelLayout, VkPipelineStageFlags srcStageMask, VkAccessFlags srcAccessMask);

    Device*                GetDevice() const { return m_device; }
    uint64_t               GetFrameId() const { return m_frameId; }
    bool                   IsRenderPassOpen() const { return m_renderPassOpen; }
    VkPipelineStageFlags   GetSwapchainStageFlags() const { return m_swapchainStageFlags; }
    const VkCommandBuffer& GetCommandBuffer() const { return m_cmd; }

private:
    friend class Device;
    friend class CommandPool;

    CommandBuffer(Device& device, VkCommandBuffer cmd);

    void SetFrameId(uint64_t frameId);
    void ResetPassState();
    bool Fail();
    bool ValidateResourceBindings();

    Device*                                                 m_device                = nullptr;
    VkCommandBuffer                                         m_cmd                   = VK_NULL_HANDLE;
    uint64_t                                                m_frameId               = 0;
    VkPipelineStageFlags                                    m_swapchainStageFlags   = 0;
    bool                                                    m_renderPassOpen        = false;
    bool                                                    m_recording             = false;
    bool                                                    m_hasError              = false;
    const GraphicsPipeline*                                 m_boundGraphicsPipeline = nullptr;
    VkFormat                                                m_colorAttachmentFormat = VK_FORMAT_UNDEFINED;
    VkFormat                                                m_depthAttachmentFormat = VK_FORMAT_UNDEFINED;
    VkRect2D                                                m_renderArea{};
    bool                                                    m_viewportScissorConfigured = false;
    std::array<const DescriptorSet*, MaxDescriptorSetCount> m_boundSets{};
};

using CommandBufferHandle = IntrusivePtr<CommandBuffer>;

}  // namespace spark::rhi
