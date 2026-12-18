#include <cstdint>
#include <string>
#include <vector>

#include "application/application.h"
#include "rhi/command_buffer.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/wsi.h"
#include "utils/file.h"

namespace {

using spark::rhi::BackbufferRenderPassType;
using spark::rhi::GraphicsPipelineDesc;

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

        auto& device                      = GetWSI().GetDevice();
        auto  renderPassInfo              = device.GetBackbufferRenderPassInfo(BackbufferRenderPassType::ColorOnly);
        renderPassInfo.clearColorValue[0] = VkClearColorValue{.float32 = {0.04F, 0.04F, 0.04F, 1.0F}};

        const GraphicsPipelineDesc pipelineDesc{
            .vertexSpirv   = m_vertexSpirv,
            .fragmentSpirv = m_fragmentSpirv,
            .vertexEntry   = "VSMain",
            .fragmentEntry = "PSMain",
            .topology      = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cullMode      = VK_CULL_MODE_NONE,
        };
        auto pipeline = device.RequestGraphicsPipeline(renderPassInfo, pipelineDesc);
        if(pipeline == nullptr)
            return false;

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(renderPassInfo))
            return false;

        cmd->BindGraphicsPipeline(*pipeline);
        cmd->Draw(3);
        cmd->EndRenderPass();

        return device.Submit(cmd);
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

int SparkMain(int argc, char** argv)
{
    TriangleSampleApp app;
    return app.Run(argc, argv) ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
