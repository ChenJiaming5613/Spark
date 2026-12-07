#include <cstdint>
#include <string>
#include <vector>

#include "application/application.h"
#include "rhi/command_buffer.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/wsi.h"
#include "utils/file.h"

namespace {

using spark::rhi::GraphicsPipelineInfo;
using spark::rhi::SwapchainRenderPassType;

class TriangleSampleApp final : public spark::application::Application
{
public:
    std::string GetName() override { return "Spark Sample: Colored Triangle"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool RenderFrame(double, double) override
    {
        if(!LoadShaders())
            return false;

        auto& device            = GetWSI().GetDevice();
        auto  pass              = device.GetSwapchainRenderPassInfo(SwapchainRenderPassType::ColorOnly);
        pass.clearColorValue[0] = VkClearColorValue{.float32 = {0.04f, 0.04f, 0.04f, 1.0f}};

        const GraphicsPipelineInfo pipelineInfo{
            .vertexSpirv   = m_vertexSpirv,
            .fragmentSpirv = m_fragmentSpirv,
            .vertexEntry   = "VSMain",
            .fragmentEntry = "PSMain",
            .topology      = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cullMode      = VK_CULL_MODE_NONE,
        };
        const auto* pipeline = device.RequestGraphicsPipeline(pass, pipelineInfo);
        if(pipeline == nullptr)
            return false;

        auto cmd = device.RequestCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;

        const bool recorded =
            cmd->BindGraphicsPipeline(*pipeline) && cmd->SetViewportAndScissor(pass.renderArea) && cmd->Draw(3);
        cmd->EndRenderPass();

        return recorded && device.Submit(cmd);
    }

private:
    bool LoadShaders()
    {
        if(!m_vertexSpirv.empty() && !m_fragmentSpirv.empty())
            return true;

        return spark::utils::ReadFile("shaders/triangle_VSMain.vert.spv", m_vertexSpirv)
               && spark::utils::ReadFile("shaders/triangle_PSMain.frag.spv", m_fragmentSpirv);
    }

    std::vector<uint32_t> m_vertexSpirv;
    std::vector<uint32_t> m_fragmentSpirv;
};

int SparkMain(int, char**)
{
    TriangleSampleApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
