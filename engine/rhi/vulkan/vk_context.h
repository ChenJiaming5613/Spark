#pragma once

#include "rhi.h"

#include <volk.h>
#include <VkBootstrap.h>

#include <memory>

namespace spark::rhi::vk {

class IWSI;
class Queue;

class Context final : public RefCounter<IContext>
{
public:
    explicit Context(ContextDesc desc);
    ~Context() override;

    GraphicsAPI        GetGraphicsAPI() const override;
    const ContextDesc& GetDesc() const override;

    IQueue& GetQueue(QueueType type, uint32_t index = 0) override;

    void* GetNativeInstance() const override;
    void* GetNativePhysicalDevice() const override;
    void* GetNativeDevice() const override;

    VkInstance       GetVkInstance() const;
    VkPhysicalDevice GetVkPhysicalDevice() const;
    VkDevice         GetVkDevice() const;

    IWSI* GetWSI() const { return m_wsi; }

    bool Initialize();

private:
    void Destroy();

    ContextDesc         m_desc;
    vkb::Instance       m_instance;
    vkb::PhysicalDevice m_physicalDevice;
    vkb::Device         m_device;

    std::unique_ptr<Queue> m_graphicsQueue;
    IWSI*                  m_wsi = nullptr;
};

ContextHandle CreateContextVK(const ContextDesc& desc);

}  // namespace spark::rhi::vk
