#include <application/application.h>
#include <rhi.h>
#include <vulkan/vk_wsi.h>

#include <array>
#include <cstdint>
#include <vector>
#include <utils/log.h>

namespace {

constexpr uint32_t WindowWidth  = 640;
constexpr uint32_t WindowHeight = 480;
constexpr uint32_t FrameCount   = 2;

struct CloseHandler final : spark::IEventHandler
{
    bool* running = nullptr;

    bool OnClose(const spark::rhi::WindowCloseEvent&)
    {
        if(running)
        {
            *running = false;
        }
        return true;
    }
};

struct FrameState
{
    spark::rhi::SemaphoreHandle   acquireSemaphore;
    spark::rhi::FenceHandle       cpuFence;
    spark::rhi::CommandListHandle commandList;
};

struct App
{
    spark::rhi::WindowHandle                 window;
    spark::rhi::ContextHandle                context;
    spark::rhi::DeviceHandle                 device;
    spark::rhi::QueueHandle                  queue;
    spark::rhi::SwapChainHandle              swapChain;
    std::array<FrameState, FrameCount>       frames;
    std::vector<spark::rhi::SemaphoreHandle> presentSemaphores;
    uint32_t                                 frameIndex = 0;
    spark::EventDispatcher                   events;
    CloseHandler                             closeHandler;
};

bool CreateSemaphores(App& app)
{
    const uint32_t imageCount = app.swapChain ? app.swapChain->GetImageCount() : 0;
    if(imageCount == 0)
    {
        SPARK_LOG_ERROR("Swapchain has no images");
        return false;
    }

    spark::rhi::SemaphoreDesc semaphoreDesc;
    for(FrameState& frame : app.frames)
    {
        frame.acquireSemaphore = app.device->CreateBinarySemaphore(semaphoreDesc);
        if(!frame.acquireSemaphore)
        {
            SPARK_LOG_ERROR("Failed to create acquire semaphore");
            return false;
        }
    }

    app.presentSemaphores.clear();
    app.presentSemaphores.reserve(imageCount);
    for(uint32_t i = 0; i < imageCount; ++i)
    {
        app.presentSemaphores.push_back(app.device->CreateBinarySemaphore(semaphoreDesc));
        if(!app.presentSemaphores.back())
        {
            SPARK_LOG_ERROR("Failed to create present semaphore");
            return false;
        }
    }
    return true;
}

bool Init(App& app)
{
    spark::application::WindowDesc desc;
    desc.width  = WindowWidth;
    desc.height = WindowHeight;
    app.window  = spark::application::CreateAppWindow(desc);
    if(!app.window)
    {
        return false;
    }

    spark::rhi::VulkanContextDesc vkDesc;
    vkDesc.apiVersion       = {1, 1, 0};
    vkDesc.wsi              = dynamic_cast<spark::rhi::vk::IWSI*>(app.window.get());
    vkDesc.enableValidation = true;
#if !defined(__ANDROID__)
    vkDesc.enableDebugUtils = true;
#endif

    spark::rhi::ContextDesc contextDesc;
    contextDesc.api         = spark::rhi::GraphicsAPI::Vulkan;
    contextDesc.backendDesc = vkDesc;

    app.context = spark::rhi::CreateContext(contextDesc);
    if(!app.context)
    {
        SPARK_LOG_ERROR("Failed to create RHI context");
        return false;
    }

    app.device = spark::rhi::CreateDevice(app.context);
    if(!app.device)
    {
        SPARK_LOG_ERROR("Failed to create RHI device");
        return false;
    }

    app.queue = app.context->GetQueue(spark::rhi::QueueType::Graphics);
    if(!app.queue)
    {
        SPARK_LOG_ERROR("Failed to get graphics queue");
        return false;
    }

    uint32_t width  = 0;
    uint32_t height = 0;
    app.window->GetSize(width, height);

    spark::rhi::SwapChainDesc swapChainDesc;
    swapChainDesc.window       = app.window.get();
    swapChainDesc.presentQueue = app.queue;
    swapChainDesc.width        = width;
    swapChainDesc.height       = height;
    swapChainDesc.textureNum   = FrameCount + 1;
    swapChainDesc.queuedFrames = FrameCount;
    swapChainDesc.flags        = spark::rhi::SwapChainFlags::VSync;

    app.swapChain = spark::rhi::CreateSwapChain(app.device, swapChainDesc);
    if(!app.swapChain)
    {
        SPARK_LOG_ERROR("Failed to create RHI swapchain");
        return false;
    }

    if(!CreateSemaphores(app))
    {
        return false;
    }

    spark::rhi::FenceDesc cpuFenceDesc;
    for(FrameState& frame : app.frames)
    {
        frame.commandList = app.device->CreateCommandList(app.queue);
        if(!frame.commandList)
        {
            SPARK_LOG_ERROR("Failed to create frame command list");
            return false;
        }

        frame.cpuFence = app.device->CreateFence(cpuFenceDesc);
        if(!frame.cpuFence)
        {
            SPARK_LOG_ERROR("Failed to create CPU frame fence");
            return false;
        }
    }
    return true;
}

void RenderFrame(App& app)
{
    FrameState& state = app.frames[app.frameIndex];
    state.cpuFence->Wait(1);

    spark::rhi::Frame frame;
    if(!app.swapChain->Acquire(frame, state.acquireSemaphore))
    {
        SPARK_LOG_ERROR("Failed to acquire swapchain image");
        return;
    }
    if(frame.imageIndex >= app.presentSemaphores.size())
    {
        SPARK_LOG_ERROR("Missing present semaphore for swapchain image");
        return;
    }
    spark::rhi::SemaphoreHandle& releaseSemaphore = app.presentSemaphores.at(frame.imageIndex);

    spark::rhi::CommandListHandle& commandList = state.commandList;
    commandList->Open();

    commandList->TransitionTextureLayout(frame.texture, frame.layout, spark::rhi::TextureLayout::TransferDst);
    commandList->ClearColorTexture(frame.texture, {1.0f, 0.2f, 0.4f, 1.0f});
    commandList->TransitionTextureLayout(frame.texture, spark::rhi::TextureLayout::TransferDst, spark::rhi::TextureLayout::PresentSrc);
    commandList->Close();

    using spark::rhi::StageFlags;
    const std::array<spark::rhi::SemaphoreSubmitDesc, 1> waits{
        spark::rhi::SemaphoreSubmitDesc{
            state.acquireSemaphore,
            StageFlags::Transfer | StageFlags::ColorAttachment,
        },
    };
    const std::array<spark::rhi::SemaphoreSubmitDesc, 1> signals{{{releaseSemaphore, StageFlags::None}}};
    const std::array<spark::rhi::CommandListHandle, 1>   commandLists{{commandList}};

    spark::rhi::QueueSubmitDesc submitDesc;
    submitDesc.waitSemaphores   = waits;
    submitDesc.commandLists     = commandLists;
    submitDesc.signalSemaphores = signals;
    submitDesc.signalFence      = state.cpuFence;
    app.device->Submit(app.queue, submitDesc);

    frame.layout = spark::rhi::TextureLayout::PresentSrc;
    if(!app.swapChain->Present(frame, releaseSemaphore))
    {
        SPARK_LOG_ERROR("Failed to present swapchain image");
    }

    app.frameIndex = (app.frameIndex + 1) % FrameCount;
}

void Shutdown(App& app)
{
    if(app.device)
    {
        app.device->WaitIdle();
    }
    app.swapChain.reset();
    for(FrameState& frame : app.frames)
    {
        frame.commandList.reset();
        frame.acquireSemaphore.reset();
        frame.cpuFence.reset();
    }
    for(spark::rhi::SemaphoreHandle& semaphore : app.presentSemaphores)
    {
        semaphore.reset();
    }
    app.presentSemaphores.clear();
    app.device.reset();
    app.context.reset();
    app.window.reset();
}

int SparkMain(int argc, char* argv[])
{
    (void)argc;
    (void)argv;

    spark::application::Initialize();

    App app;
    if(!Init(app))
    {
        Shutdown(app);
        spark::application::Shutdown();
        return 1;
    }

    bool running             = true;
    app.closeHandler.running = &running;
    app.events.RegisterHandler<spark::rhi::WindowCloseEvent, CloseHandler, &CloseHandler::OnClose>(&app.closeHandler);

    while(running)
    {
        spark::application::PollEvents(app.window, app.events);
        app.events.Dispatch();

        if(!running)
        {
            break;
        }

        if(app.window->ShouldResize() || app.swapChain->NeedsRebuild())
        {
            uint32_t width  = 0;
            uint32_t height = 0;
            app.window->GetSize(width, height);
            if(width != 0 && height != 0)
            {
                if(!app.swapChain->Resize(width, height))
                {
                    SPARK_LOG_ERROR("Failed to resize swapchain");
                }
                if(!CreateSemaphores(app))
                {
                    break;
                }
            }
        }

        RenderFrame(app);
    }

    Shutdown(app);
    spark::application::Shutdown();
    return 0;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
