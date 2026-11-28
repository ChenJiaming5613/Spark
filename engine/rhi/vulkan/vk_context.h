#pragma once

#include "rhi.h"

#include <volk.h>
#include <VkBootstrap.h>

namespace spark::rhi::vk {

class IWSI;

class Context final : public IContext, public std::enable_shared_from_this<Context>
{
public:
    explicit Context(const ContextDesc& desc);
    ~Context();

    GraphicsAPI        GetGraphicsAPI() const override;
    const ContextDesc& GetDesc() const override;

    QueueHandle GetQueue(QueueType type, uint32_t index = 0) override;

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

    ContextDesc        m_desc;
    vkb::Instance      m_instance;
    vkb::PhysicalDevice m_physicalDevice;
    vkb::Device        m_device;

    QueueHandle       m_graphicsQueue;
    IWSI* m_wsi = nullptr;
};

ContextHandle CreateContextVK(const ContextDesc& desc);

}  // namespace spark::rhi::vk
