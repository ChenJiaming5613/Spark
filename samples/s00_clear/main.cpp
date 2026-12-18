#include <numbers>
#include <cmath>
#include "application/application.h"
#include "rhi/wsi.h"

namespace {

class ClearSampleApp final : public spark::application::Application
{
public:
    std::string GetName() override { return "Spark Sample: Clear"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool RenderFrame(double, double elapsedTime) override
    {
        auto& device = GetWSI().GetDevice();
        auto  cmd    = device.AllocateCommandBuffer();
        if(!cmd)
        {
            return false;
        }

        auto renderPassInfo = device.GetBackbufferRenderPassInfo(spark::rhi::BackbufferRenderPassType::ColorOnly);
        renderPassInfo.clearColorValue[0] = CalcClearColor(elapsedTime);
        if(!cmd->BeginRenderPass(renderPassInfo))
            return false;
        cmd->EndRenderPass();
        return device.Submit(cmd);
    }

private:
    static VkClearColorValue CalcClearColor(double elapsedTime)
    {
        constexpr double  CycleSeconds = 6.0;
        constexpr double  Turn         = 2.0 * std::numbers::pi;
        const double      phase        = Turn * elapsedTime / CycleSeconds;
        VkClearColorValue clearColor{};
        for(uint32_t channel = 0; channel < 3; ++channel)
        {
            clearColor.float32[channel] = static_cast<float>(0.5F + (0.5F * std::sin(phase + (channel * Turn / 3.0F))));
        }

        clearColor.float32[3] = 1.0F;
        return clearColor;
    }
};

int SparkMain(int argc, char** argv)
{
    ClearSampleApp app;
    return app.Run(argc, argv) ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
