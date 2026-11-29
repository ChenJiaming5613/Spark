#include <application/application.h>
#include <rhi.h>

#include <cmath>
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
    void RenderFrame(double deltaTime) override
    {
        constexpr double PhaseStep = 2.0 * 3.14159265358979323846 / 3.0;

        m_elapsed += deltaTime;
        const float r = static_cast<float>(0.5 + (0.5 * std::sin(m_elapsed)));
        const float g = static_cast<float>(0.5 + (0.5 * std::sin(m_elapsed + PhaseStep)));
        const float b = static_cast<float>(0.5 + (0.5 * std::sin(m_elapsed + (2.0 * PhaseStep))));

        spark::rhi::IDevice* device = GetDevice();
        spark::rhi::Frame&   frame  = GetCurrentFrame();

        auto cmd = device->RequestCommandList();
        if(cmd.Get() == nullptr)
        {
            return;
        }

        cmd->Open();
        cmd->TransitionTextureLayout(*frame.texture, frame.layout, spark::rhi::TextureLayout::TransferDst);
        cmd->ClearColorTexture(*frame.texture, {.r = r, .g = g, .b = b, .a = 1.0F});
        cmd->TransitionTextureLayout(*frame.texture, spark::rhi::TextureLayout::TransferDst, spark::rhi::TextureLayout::PresentSrc);
        cmd->Close();

        frame.layout = spark::rhi::TextureLayout::PresentSrc;
        device->Submit(cmd);
    }

private:
    double m_elapsed = 0.0;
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
