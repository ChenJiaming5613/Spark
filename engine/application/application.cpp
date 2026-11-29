#include "application.h"
#include "sdl_window.h"

#include <SDL3/SDL.h>
#include <utils/log.h>
#include <vulkan/vk_wsi.h>

#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <variant>

namespace spark::application {

namespace {

const char* GetGraphicsAPIName(rhi::GraphicsAPI api)
{
    switch(api)
    {
        case rhi::GraphicsAPI::Vulkan:
            return "Vulkan";
        case rhi::GraphicsAPI::D3D12:
            return "D3D12";
        case rhi::GraphicsAPI::Unknown:
        default:
            return "Unknown";
    }
}

}  // namespace

void Initialize()
{
    InitializeLog();
    SDL_SetAppMetadata("Spark Sandbox", "1.0", "com.jiamingchen.sparksandbox");
    if(!SDL_Init(SDL_INIT_VIDEO))
    {
        SPARK_LOG_ERROR("[Application] SDL_Init failed: {}", SDL_GetError());
    }
}

void Shutdown()
{
    SDL_Quit();
    ShutdownLog();
}

rhi::WindowHandle CreateAppWindow(const WindowDesc& desc, rhi::GraphicsAPI api)
{
    const SDL_WindowFlags flags = api == rhi::GraphicsAPI::Vulkan ? SDL_WINDOW_VULKAN : SDL_WindowFlags{0};
    SDL_Window* window = SDL_CreateWindow(desc.title, static_cast<int>(desc.width), static_cast<int>(desc.height), flags);
    if(window == nullptr)
    {
        SPARK_LOG_ERROR("[Application] SDL_CreateWindow failed: {}", SDL_GetError());
        return nullptr;
    }
    return std::make_shared<SDLWindow>(window);
}

void PollEvents(const rhi::WindowHandle& window, IEventDispatcher& dispatcher)
{
    if(window)
    {
        window->PollEvents(dispatcher);
    }
}

rhi::ContextDesc CreateDefaultContextDesc()
{
    rhi::ContextDesc       desc;
    rhi::VulkanContextDesc vkDesc;
    vkDesc.enableValidation = true;
#if !defined(__ANDROID__)
    vkDesc.enableDebugUtils = true;
#endif
    desc.backendDesc = vkDesc;
    return desc;
}

Application::Application(ApplicationDesc desc)
    : m_desc(std::move(desc))
{
}

Application::~Application()
{
    Shutdown();
}

bool Application::Init()
{
    if(m_initialized)
    {
        return true;
    }

    spark::application::Initialize();
    m_initialized = true;
    m_running     = true;

    if(m_desc.frameCount == 0)
    {
        SPARK_LOG_ERROR("[Application] frameCount must be greater than 0");
        return false;
    }

    m_window = CreateAppWindow(m_desc.windowDesc, m_desc.contextDesc.api);
    if(!m_window)
    {
        return false;
    }
    m_sdlWindow = dynamic_cast<SDLWindow*>(m_window.get());

    rhi::ContextDesc contextDesc = m_desc.contextDesc;
    if(contextDesc.api == rhi::GraphicsAPI::Vulkan)
    {
        if(rhi::VulkanContextDesc* vkDesc = std::get_if<rhi::VulkanContextDesc>(&contextDesc.backendDesc))
        {
            vkDesc->wsi = dynamic_cast<rhi::vk::IWSI*>(m_window.get());
        }
    }

    m_context = rhi::CreateContext(contextDesc);
    if(!m_context)
    {
        SPARK_LOG_ERROR("[Application] Failed to create RHI context");
        return false;
    }

    m_device = rhi::CreateDevice(*m_context);
    if(!m_device)
    {
        SPARK_LOG_ERROR("[Application] Failed to create RHI device");
        return false;
    }

    m_queue = &m_context->GetQueue(rhi::QueueType::Graphics);

    if(!CreateFrameResources() || !CreateSwapChain() || !CreateSemaphores())
    {
        return false;
    }

    m_events.RegisterHandler<rhi::WindowCloseEvent, Application, &Application::HandleWindowClose>(this);
    m_lastFrameTime = std::chrono::steady_clock::now();
    return true;
}

void Application::Shutdown()
{
    if(!m_initialized)
    {
        return;
    }

    m_running = false;
    ShutdownRHI();
    spark::application::Shutdown();
    m_initialized = false;
}

int Application::Run()
{
    if(!Init())
    {
        Shutdown();
        return 1;
    }

    while(m_running)
    {
        spark::application::PollEvents(m_window, m_events);
        m_events.Dispatch();
        if(!m_running)
        {
            break;
        }

        HandleResize();
        if(!m_running)
        {
            break;
        }

        RenderNextFrame();
    }

    Shutdown();
    return 0;
}

bool Application::CreateFrameResources()
{
    m_frames.resize(m_desc.frameCount);

    const rhi::FenceDesc fenceDesc;
    for(FrameState& frame : m_frames)
    {
        frame.cpuFence = m_device->CreateFence(fenceDesc);
        if(!frame.cpuFence)
        {
            SPARK_LOG_ERROR("[Application] Failed to create CPU frame fence");
            return false;
        }
    }
    return true;
}

bool Application::CreateSwapChain()
{
    uint32_t width  = 0;
    uint32_t height = 0;
    m_window->GetSize(width, height);

    rhi::SwapChainDesc desc;
    desc.window       = m_window.get();
    desc.presentQueue = m_queue;
    desc.width        = width;
    desc.height       = height;
    desc.textureNum   = m_desc.swapChainImageCount != 0 ? m_desc.swapChainImageCount : m_desc.frameCount + 1;
    desc.queuedFrames = m_desc.frameCount;
    desc.flags        = m_desc.swapChainFlags;

    m_swapChain = rhi::CreateSwapChain(*m_device, desc);
    if(!m_swapChain)
    {
        SPARK_LOG_ERROR("[Application] Failed to create RHI swapchain");
        return false;
    }
    return true;
}

bool Application::CreateSemaphores()
{
    const uint32_t imageCount = m_swapChain ? m_swapChain->GetImageCount() : 0;
    if(imageCount == 0)
    {
        SPARK_LOG_ERROR("[Application] Swapchain has no images");
        return false;
    }

    const rhi::SemaphoreDesc semaphoreDesc;
    for(FrameState& frame : m_frames)
    {
        frame.acquireSemaphore = m_device->CreateBinarySemaphore(semaphoreDesc);
        if(!frame.acquireSemaphore)
        {
            SPARK_LOG_ERROR("[Application] Failed to create acquire semaphore");
            return false;
        }
    }

    m_presentSemaphores.clear();
    m_presentSemaphores.reserve(imageCount);
    for(uint32_t i = 0; i < imageCount; ++i)
    {
        m_presentSemaphores.push_back(m_device->CreateBinarySemaphore(semaphoreDesc));
        if(!m_presentSemaphores.back())
        {
            SPARK_LOG_ERROR("[Application] Failed to create present semaphore");
            return false;
        }
    }
    return true;
}

void Application::HandleResize()
{
    if(!m_window || !m_swapChain)
    {
        return;
    }

    if(!m_window->ShouldResize() && !m_swapChain->NeedsRebuild())
    {
        return;
    }

    uint32_t width  = 0;
    uint32_t height = 0;
    m_window->GetSize(width, height);
    if(width == 0 || height == 0)
    {
        return;
    }

    if(!m_swapChain->Resize(width, height))
    {
        SPARK_LOG_ERROR("[Application] Failed to resize swapchain");
        return;
    }
    if(!CreateSemaphores())
    {
        Stop();
        return;
    }

    OnResize(width, height);
}

void Application::RenderNextFrame()
{
    if(m_frames.empty() || !m_swapChain)
    {
        return;
    }

    const auto   now       = std::chrono::steady_clock::now();
    const double deltaTime = std::chrono::duration<double>(now - m_lastFrameTime).count();
    m_lastFrameTime        = now;

    UpdateWindowTitle(deltaTime);

    FrameState& state = m_frames[m_frameIndex];
    state.cpuFence->Wait(1);
    m_device->RetireSubmissions();

    if(!m_swapChain->Acquire(m_frame, *state.acquireSemaphore))
    {
        SPARK_LOG_ERROR("[Application] Failed to acquire swapchain image");
        return;
    }
    if(m_frame.imageIndex >= m_presentSemaphores.size())
    {
        SPARK_LOG_ERROR("[Application] Missing present semaphore for swapchain image");
        return;
    }
    rhi::SemaphoreHandle& releaseSemaphore = m_presentSemaphores[m_frame.imageIndex];

    m_device->BeginFrame(m_frameIndex, state.acquireSemaphore, releaseSemaphore, state.cpuFence);
    RenderFrame(deltaTime);
    m_device->EndFrame();

    if(!m_swapChain->Present(m_frame, *releaseSemaphore))
    {
        SPARK_LOG_ERROR("[Application] Failed to present swapchain image");
    }

    m_frameIndex = (m_frameIndex + 1) % static_cast<uint32_t>(m_frames.size());
}

void Application::UpdateWindowTitle(double deltaTime)
{
    if(m_sdlWindow == nullptr)
    {
        return;
    }

    const double       fps = deltaTime > 0.0 ? 1.0 / deltaTime : 0.0;
    std::ostringstream stream;
    stream << (m_desc.windowDesc.title != nullptr ? m_desc.windowDesc.title : "Spark") << " | "
           << (m_context.Get() != nullptr ? GetGraphicsAPIName(m_context->GetGraphicsAPI()) : "Unknown") << " | "
           << std::fixed << std::setprecision(0) << fps << " FPS"
           << " | " << std::setprecision(1) << deltaTime * 1000.0 << " ms";
    const std::string title = stream.str();
    m_sdlWindow->SetTitle(title.c_str());
}

void Application::ShutdownRHI()
{
    if(m_device)
    {
        m_device->WaitIdle();
    }

    m_swapChain.Reset();
    for(FrameState& frame : m_frames)
    {
        frame.acquireSemaphore.Reset();
        frame.cpuFence.Reset();
    }
    m_frames.clear();
    for(rhi::SemaphoreHandle& semaphore : m_presentSemaphores)
    {
        semaphore.Reset();
    }
    m_presentSemaphores.clear();
    m_queue = nullptr;
    m_device.Reset();
    m_context.Reset();
    m_sdlWindow = nullptr;
    m_window.reset();
}

bool Application::HandleWindowClose(const rhi::WindowCloseEvent&)
{
    Stop();
    OnClose();
    return true;
}

}  // namespace spark::application
