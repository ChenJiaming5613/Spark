#include "vk_commandlist.h"
#include "vk_common.h"
#include "vk_conversion.h"
#include "vk_device.h"
#include "vk_texture.h"

namespace spark::rhi::vk {

CommandList::CommandList(Device& device, VkCommandBuffer commandBuffer)
    : m_device(device)
    , m_commandBuffer(commandBuffer)
{
}

CommandList::~CommandList()
{
    if(m_commandBuffer != VK_NULL_HANDLE)
    {
        const Device& owner = static_cast<const Device&>(m_device);
        vkFreeCommandBuffers(owner.GetDevice(), owner.GetCommandPool(), 1, &m_commandBuffer);
    }
}

void CommandList::Open()
{
    VK_CHECK(vkResetCommandBuffer(m_commandBuffer, 0));
    const VkCommandBufferBeginInfo beginInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                                                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    VK_CHECK(vkBeginCommandBuffer(m_commandBuffer, &beginInfo));
}

void CommandList::Close()
{
    VK_CHECK(vkEndCommandBuffer(m_commandBuffer));
}

void CommandList::ClearColorTexture(ITexture& texture, const Color& clearValue)
{
    const VkClearColorValue       vkClearColor     = {{clearValue.r, clearValue.g, clearValue.b, clearValue.a}};
    const VkImageSubresourceRange subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    vkCmdClearColorImage(m_commandBuffer, static_cast<Texture&>(texture).GetImage(),
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &vkClearColor, 1, &subresourceRange);
}

void CommandList::TransitionTextureLayout(ITexture& texture, TextureLayout oldLayout, TextureLayout newLayout)
{
    const BarrierParams params = GetBarrierParams(oldLayout, newLayout);

    VkImageMemoryBarrier barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                                    nullptr,
                                    params.srcAccess,
                                    params.dstAccess,
                                    ToVkImageLayout(oldLayout),
                                    ToVkImageLayout(newLayout),
                                    VK_QUEUE_FAMILY_IGNORED,
                                    VK_QUEUE_FAMILY_IGNORED,
                                    static_cast<Texture&>(texture).GetImage(),
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};

    vkCmdPipelineBarrier(m_commandBuffer, params.srcStage, params.dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    static_cast<Texture&>(texture).SetLayout(newLayout);
}

}  // namespace spark::rhi::vk
