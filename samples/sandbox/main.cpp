#include <application/application.h>
#include <rhi.h>
#include <vulkan/vk_context.h>
#include <vulkan/vk_device.h>
#include <cstdint>

namespace {

constexpr uint32_t WindowWidth  = 640;
constexpr uint32_t WindowHeight = 480;

struct App
{
    spark::application::WindowHandle window;
    spark::rhi::vk::Context          context;
    spark::rhi::DeviceHandle         device;
    spark::rhi::FenceHandle          fence;
    spark::rhi::SwapChainHandle      swapChain;

    void OnResize(uint32_t width, uint32_t height)
    {
        if(width == 0 || height == 0)
        {
            return;
        }
        if(!swapChain->Resize(width, height))
        {
            fprintf(stderr, "Failed to resize swapchain\n");
        }
    }
};

bool Init(App& app)
{
    spark::application::WindowDesc desc;
    desc.width  = WindowWidth;
    desc.height = WindowHeight;
    app.window  = spark::application::CreateWindow(desc);
    if(!app.window)
    {
        return false;
    }

    if(!app.context.InitializeInstance())
    {
        fprintf(stderr, "Failed to initialize Vulkan instance\n");
        return false;
    }

    void* surface = app.window->CreateVulkanSurface(app.context.GetInstance());
    if(surface == nullptr)
    {
        return false;
    }

    if(!app.context.InitializeDevice(surface))
    {
        fprintf(stderr, "Failed to initialize Vulkan device\n");
        return false;
    }

    spark::rhi::DeviceDesc deviceDesc;
    deviceDesc.nativeDevice         = app.context.GetDevice();
    deviceDesc.nativePhysicalDevice = app.context.GetPhysicalDevice();
    deviceDesc.nativeQueue          = app.context.GetQueue();
    deviceDesc.queueFamilyIndex     = app.context.GetQueueFamilyIndex();
    app.device                      = spark::rhi::vk::CreateDevice(deviceDesc);
    app.fence                       = app.device->CreateFence();

    uint32_t width  = 0;
    uint32_t height = 0;
    app.window->GetSize(width, height);
    spark::rhi::SwapChainDesc swapChainDesc;
    swapChainDesc.nativeSurface = surface;
    swapChainDesc.width         = width;
    swapChainDesc.height        = height;
    app.swapChain               = app.device->CreateSwapChain(swapChainDesc);
    return app.swapChain != nullptr;
}

void RenderFrame(App& app)
{
    spark::rhi::Frame frame;
    if(!app.swapChain->Acquire(frame))
    {
        fprintf(stderr, "Failed to acquire swapchain image\n");
        return;
    }

    spark::rhi::CommandListHandle commandList = app.device->CreateCommandList();
    commandList->Open();

    commandList->TransitionTextureLayout(frame.texture, frame.layout, spark::rhi::TextureLayout::eTransferDst);
    commandList->ClearColorTexture(frame.texture, {0.1f, 0.2f, 0.4f, 1.0f});
    commandList->TransitionTextureLayout(frame.texture, spark::rhi::TextureLayout::eTransferDst, spark::rhi::TextureLayout::ePresentSrc);
    commandList->Close();

    const uint64_t fenceValue = app.device->Submit(commandList);
    app.device->WaitForFence(app.fence, fenceValue);

    frame.layout = spark::rhi::TextureLayout::ePresentSrc;
    if(!app.swapChain->Present(frame))
    {
        fprintf(stderr, "Failed to present swapchain image\n");
    }
}

void Shutdown(App& app)
{
    app.swapChain.reset();
    app.fence.reset();
    app.device.reset();
    app.context.Destroy();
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
    while(running)
    {
        spark::application::PollEvents([&](const spark::application::Event& event) {
            if(event.type == spark::application::EventType::eQuit)
            {
                running = false;
            }
            else if(event.type == spark::application::EventType::eWindowResized)
            {
                app.OnResize(event.width, event.height);
            }
        });

        if(!running)
        {
            break;
        }

        RenderFrame(app);
    }

    Shutdown(app);
    spark::application::Shutdown();
    return 0;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
