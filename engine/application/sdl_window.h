#pragma once

#include <rhi/window.h>
#include <vulkan/vk_wsi.h>

struct SDL_Window;

namespace spark::application {

class SDLWindow final : public rhi::IWindow, public rhi::vk::IWSI
{
public:
    explicit SDLWindow(SDL_Window* window);
    ~SDLWindow() override;

    void* GetNativeWindow() const override;

    void SetTitle(const char* title);

    void GetSize(uint32_t& width, uint32_t& height) const override;

    bool ShouldResize() const override;
    void NotifySwapChainSize(uint32_t width, uint32_t height) override;

    bool IsAlive() const override;
    void PollEvents(IEventDispatcher& dispatcher) override;

    std::vector<std::string> GetVulkanInstanceExtensions() const override;
    std::vector<std::string> GetVulkanDeviceExtensions() const override;

    VkSurfaceKHR CreateVulkanSurface(VkInstance instance) override;
    void         DestroyVulkanSurface(VkInstance instance, VkSurfaceKHR surface) override;

private:
    SDL_Window* m_window       = nullptr;
    bool        m_alive        = true;
    bool        m_shouldResize = false;
};

}  // namespace spark::application
