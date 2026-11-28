#include <application/application.h>
#include <rhi.h>
#include <vulkan/vk_wsi.h>

#include <array>
#include <cstdint>
#include <utils/log.h>

namespace {

constexpr uint32_t WindowWidth  = 640;
constexpr uint32_t WindowHeight = 480;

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

struct App
{
    spark::rhi::WindowHandle window;
    spark::rhi::ContextHandle        context;
    spark::rhi::DeviceHandle         device;
    spark::rhi::QueueHandle          queue;
    spark::rhi::SwapChainHandle      swapChain;
    spark::rhi::FenceHandle          acquireFence;
    spark::rhi::FenceHandle          releaseFence;
    spark::EventDispatcher      events;
    CloseHandler                     closeHandler;
};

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
    vkDesc.apiVersion = {1, 1, 0};
    vkDesc.wsi =
        dynamic_cast<spark::rhi::vk::IWSI*>(app.window.get());
#if !defined(__ANDROID__)
    vkDesc.enableDebugUtils = true;
#endif

    spark::rhi::ContextDesc contextDesc;
    contextDesc.api         = spark::rhi::GraphicsAPI::eVulkan;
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

    app.queue = app.context->GetQueue(spark::rhi::QueueType::eGraphics);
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
    swapChainDesc.textureNum   = 3;
    swapChainDesc.flags        = spark::rhi::SwapChainFlags::eVSync;

    app.swapChain = spark::rhi::CreateSwapChain(app.device, swapChainDesc);
    if(!app.swapChain)
    {
        SPARK_LOG_ERROR("Failed to create RHI swapchain");
        return false;
    }

    spark::rhi::FenceDesc semaphoreDesc;
    semaphoreDesc.type    = spark::rhi::FenceType::eBinarySemaphore;
    app.acquireFence = app.device->CreateFence(semaphoreDesc);
    app.releaseFence = app.device->CreateFence(semaphoreDesc);
    return app.acquireFence && app.releaseFence;
}

void RenderFrame(App& app)
{
    spark::rhi::Frame frame;
    if(!app.swapChain->Acquire(frame, app.acquireFence))
    {
        SPARK_LOG_ERROR("Failed to acquire swapchain image");
        return;
    }

    spark::rhi::CommandListHandle commandList = app.device->CreateCommandList(app.queue);
    commandList->Open();

    commandList->TransitionTextureLayout(frame.texture, frame.layout, spark::rhi::TextureLayout::eTransferDst);
    commandList->ClearColorTexture(frame.texture, {1.0f, 0.2f, 0.4f, 1.0f});
    commandList->TransitionTextureLayout(frame.texture, spark::rhi::TextureLayout::eTransferDst,
                                         spark::rhi::TextureLayout::ePresentSrc);
    commandList->Close();

    using spark::rhi::StageFlags;
    const std::array<spark::rhi::FenceSubmitDesc, 1> waits{{{app.acquireFence, 0,
                                                              StageFlags::eTransfer | StageFlags::eColorAttachment}}};
    const std::array<spark::rhi::FenceSubmitDesc, 1> signals{{{app.releaseFence, 0, StageFlags::eNone}}};
    const std::array<spark::rhi::CommandListHandle, 1> commandLists{{commandList}};

    spark::rhi::QueueSubmitDesc submitDesc;
    submitDesc.waitFences    = waits;
    submitDesc.commandLists  = commandLists;
    submitDesc.signalFences  = signals;
    app.device->Submit(app.queue, submitDesc);

    frame.layout = spark::rhi::TextureLayout::ePresentSrc;
    if(!app.swapChain->Present(frame, app.releaseFence))
    {
        SPARK_LOG_ERROR("Failed to present swapchain image");
    }
}

void Shutdown(App& app)
{
    app.swapChain.reset();
    app.acquireFence.reset();
    app.releaseFence.reset();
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

    bool running = true;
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
            if(width != 0 && height != 0 && !app.swapChain->Resize(width, height))
            {
                SPARK_LOG_ERROR("Failed to resize swapchain");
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
