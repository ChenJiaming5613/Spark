#include "vk_commandlist.h"
#include "vk_common.h"
#include "vk_conversion.h"
#include "vk_device.h"
#include "vk_texture.h"

namespace spark::rhi::vk {

CommandList::CommandList(const DeviceHandle& device, VkCommandBuffer commandBuffer)
    : m_device(device)
    , m_commandBuffer(commandBuffer)
{
}

CommandList::~CommandList()
{
    const Device* device = static_cast<const Device*>(m_device.get());
    vkFreeCommandBuffers(device->GetDevice(), device->GetCommandPool(), 1, &m_commandBuffer);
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

void CommandList::ClearColorTexture(const TextureHandle& texture, const Color& clearValue)
{
    const VkClearColorValue vkClearColor = {{clearValue.r, clearValue.g, clearValue.b, clearValue.a}};

    const VkImageSubresourceRange subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    vkCmdClearColorImage(m_commandBuffer, reinterpret_cast<VkImage>(texture->GetNativeImage()),
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &vkClearColor, 1, &subresourceRange);
}

void CommandList::TransitionTextureLayout(const TextureHandle& texture, TextureLayout oldLayout, TextureLayout newLayout)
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
                                    reinterpret_cast<VkImage>(texture->GetNativeImage()),
                                    {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};

    vkCmdPipelineBarrier(m_commandBuffer, params.srcStage, params.dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    static_cast<Texture*>(texture.get())->SetLayout(newLayout);
}

}  // namespace spark::rhi::vk
