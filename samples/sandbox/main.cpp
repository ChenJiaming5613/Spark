#include <application/application.h>
#include <rhi.h>

#include <cstdint>

namespace {

constexpr uint32_t WindowWidth  = 640;
constexpr uint32_t WindowHeight = 480;

spark::application::ApplicationDesc CreateAppDesc()
{
    spark::application::ApplicationDesc desc;
    desc.windowDesc.title  = "Spark Sample: Sandbox";
    desc.windowDesc.width  = WindowWidth;
    desc.windowDesc.height = WindowHeight;
    return desc;
}

class SandboxApp final : public spark::application::Application
{
public:
    SandboxApp()
        : Application(CreateAppDesc())
    {
    }

protected:
    void OnFrame(spark::rhi::ICommandList& commandList, const spark::rhi::Frame& frame) override
    {
        commandList.ClearColorTexture(*frame.texture, {.r = 1.0F, .g = 0.2F, .b = 0.4F, .a = 1.0F});
    }
};

int SparkMain(int argc, char* argv[])
{
    (void)argc;
    (void)argv;

    SandboxApp app;
    return app.Run();
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
