#pragma once

#include "rhi.h"

#include <volk.h>

namespace spark::rhi::vk {

class Device;

class CommandList final : public RefCounter<ICommandList>
{
public:
    CommandList(Device& device, VkCommandBuffer commandBuffer);
    ~CommandList() override;

    void Open() override;
    void Close() override;

    void ClearColorTexture(ITexture& texture, const Color& clearValue) override;
    void TransitionTextureLayout(ITexture& texture, TextureLayout oldLayout, TextureLayout newLayout) override;

    VkCommandBuffer GetCommandBuffer() const { return m_commandBuffer; }

private:
    Device&         m_device;
    VkCommandBuffer m_commandBuffer;
};

}  // namespace spark::rhi::vk
