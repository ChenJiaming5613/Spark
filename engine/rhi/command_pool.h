#pragma once

#include <vector>
#include <volk.h>
#include "command_buffer.h"

namespace spark::rhi {

class Device;

class CommandPool
{
public:
    CommandPool(Device& device, uint32_t queueFamilyIndex);
    ~CommandPool();

    CommandPool(CommandPool&&) noexcept;
    CommandPool& operator=(CommandPool&&) noexcept;

    CommandPool(const CommandPool&)            = delete;
    CommandPool& operator=(const CommandPool&) = delete;

    CommandBufferHandle AllocateCommandBuffer();

    [[nodiscard]] bool IsValid() const { return m_commandPool != VK_NULL_HANDLE; }

    [[nodiscard]] bool Reset();

    [[nodiscard]] bool Clear();

private:
    Device*                      m_device;
    VkCommandPool                m_commandPool = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> m_commandBuffers;
    uint32_t                     m_commandBufferIndex = 0;
};

}  // namespace spark::rhi