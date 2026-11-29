#include <application/application.h>
#include <rhi.h>

#include <cstdint>

namespace {

constexpr uint32_t WindowWidth  = 640;
constexpr uint32_t WindowHeight = 480;

spark::application::ApplicationDesc CreateAppDesc()
{
    spark::application::ApplicationDesc desc;
    desc.windowDesc.title  = "Spark Sample: Clear";
    desc.windowDesc.width  = WindowWidth;
    desc.windowDesc.height = WindowHeight;
    return desc;
}

class ClearApp final : public spark::application::Application
{
public:
    ClearApp()
        : Application(CreateAppDesc())
    {
    }

protected:
    void RenderFrame(double) override
    {
        spark::rhi::IDevice* device = GetDevice();
        spark::rhi::Frame&   frame  = GetCurrentFrame();

        auto cmd = device->RequestCommandList();
        if(cmd.Get() == nullptr)
        {
            return;
        }

        cmd->Open();
        cmd->TransitionTextureLayout(*frame.texture, frame.layout, spark::rhi::TextureLayout::TransferDst);
        cmd->ClearColorTexture(*frame.texture, {.r = 1.0F, .g = 1.0F, .b = 0.4F, .a = 1.0F});
        cmd->TransitionTextureLayout(*frame.texture, spark::rhi::TextureLayout::TransferDst, spark::rhi::TextureLayout::PresentSrc);
        cmd->Close();

        frame.layout = spark::rhi::TextureLayout::PresentSrc;
        device->Submit(cmd);
    }
};

int SparkMain(int argc, char* argv[])
{
    (void)argc;
    (void)argv;

    ClearApp app;
    return app.Run();
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
