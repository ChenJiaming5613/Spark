#pragma once

#include "rhi.h"

#include <volk.h>

namespace spark::rhi::vk {

class Queue final : public IQueue
{
public:
    Queue(VkQueue queue, uint32_t familyIndex, QueueType type)
        : m_queue(queue)
        , m_familyIndex(familyIndex)
        , m_type(type)
    {
    }

    QueueType GetType() const override { return m_type; }

    void* GetNativeObject() const override { return reinterpret_cast<void*>(m_queue); }

    VkQueue  GetQueue() const { return m_queue; }
    uint32_t GetFamilyIndex() const { return m_familyIndex; }

private:
    VkQueue   m_queue       = VK_NULL_HANDLE;
    uint32_t  m_familyIndex = 0;
    QueueType m_type        = QueueType::Graphics;
};

}  // namespace spark::rhi::vk
