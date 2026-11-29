#pragma once

#include <rhi.h>

#include <chrono>
#include <cstdint>
#include <vector>

namespace spark::application {

class SDLWindow;

struct WindowDesc
{
    const char* title  = "Spark";
    uint32_t    width  = 640;
    uint32_t    height = 480;
};

rhi::ContextDesc CreateDefaultContextDesc();

struct ApplicationDesc
{
    WindowDesc          windowDesc;
    rhi::ContextDesc    contextDesc         = CreateDefaultContextDesc();
    uint32_t            frameCount          = 2;
    uint32_t            swapChainImageCount = 0;  // 0 means frameCount + 1.
    rhi::SwapChainFlags swapChainFlags      = rhi::SwapChainFlags::VSync;
};

void              Initialize();
void              Shutdown();
rhi::WindowHandle CreateAppWindow(const WindowDesc& desc, rhi::GraphicsAPI api);
void              PollEvents(const rhi::WindowHandle& window, IEventDispatcher& dispatcher);

class Application
{
public:
    explicit Application(ApplicationDesc desc = {});
    virtual ~Application();

    Application(const Application&)            = delete;
    Application& operator=(const Application&) = delete;

    bool Init();
    void Shutdown();
    int  Run();

protected:
    virtual void RenderFrame(double deltaTime) { (void)deltaTime; }

    virtual void UpdateWindowTitle(double deltaTime);

    virtual void OnResize(uint32_t width, uint32_t height)
    {
        (void)width;
        (void)height;
    }

    virtual void OnClose() {}

    rhi::IWindow*          GetWindow() const { return m_window.get(); }
    rhi::IDevice*          GetDevice() const { return m_device; }
    rhi::IQueue*           GetQueue() const { return m_queue; }
    rhi::ISwapChain*       GetSwapChain() const { return m_swapChain; }
    const ApplicationDesc& GetDesc() const { return m_desc; }

    rhi::Frame& GetCurrentFrame() { return m_frame; }

    void Stop() { m_running = false; }

private:
    struct FrameState
    {
        rhi::SemaphoreHandle acquireSemaphore;
        rhi::FenceHandle     cpuFence;
    };

    bool CreateFrameResources();
    bool CreateSwapChain();
    bool CreateSemaphores();
    void HandleResize();
    void RenderNextFrame();
    void ShutdownRHI();
    bool HandleWindowClose(const rhi::WindowCloseEvent& event);

    ApplicationDesc                       m_desc;
    rhi::WindowHandle                     m_window;
    SDLWindow*                            m_sdlWindow = nullptr;
    rhi::ContextHandle                    m_context;
    rhi::DeviceHandle                     m_device;
    rhi::IQueue*                          m_queue = nullptr;
    rhi::SwapChainHandle                  m_swapChain;
    rhi::Frame                            m_frame;
    std::vector<FrameState>               m_frames;
    std::vector<rhi::SemaphoreHandle>     m_presentSemaphores;
    uint32_t                              m_frameIndex = 0;
    std::chrono::steady_clock::time_point m_lastFrameTime;
    EventDispatcher                       m_events;
    bool                                  m_running     = true;
    bool                                  m_initialized = false;
};

}  // namespace spark::application

#ifdef __ANDROID__
#include <SDL3/SDL_main.h>
#define SPARK_APPLICATION_MAIN(UserMain)                                                                               \
    extern "C" int SDL_main(int argc, char* argv[])                                                                    \
    {                                                                                                                  \
        return (UserMain)(argc, argv);                                                                                 \
    }
#else
#define SPARK_APPLICATION_MAIN(UserMain)                                                                               \
    int main(int argc, char* argv[])                                                                                   \
    {                                                                                                                  \
        return (UserMain)(argc, argv);                                                                                 \
    }
#endif
