#pragma once
#include "rhi.h"
#include <volk.h>

namespace spark::rhi::vk {

class Device;

class CommandList final : public ICommandList
{
public:
    CommandList(const DeviceHandle& device, VkCommandBuffer commandBuffer);
    ~CommandList();

    void Open() override;
    void Close() override;

    void ClearColorTexture(const TextureHandle& texture, const Color& clearValue) override;
    void TransitionTextureLayout(const TextureHandle& texture, TextureLayout oldLayout, TextureLayout newLayout) override;

    VkCommandBuffer GetCommandBuffer() const { return m_commandBuffer; }

private:
    DeviceHandle    m_device;
    VkCommandBuffer m_commandBuffer;
};

}  // namespace spark::rhi::vk
