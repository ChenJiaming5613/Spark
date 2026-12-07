#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "application/application.h"
#include "rhi/buffer.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/wsi.h"
#include "utils/file.h"

namespace {

using spark::rhi::BufferHandle;
using spark::rhi::BufferInfo;
using spark::rhi::BufferMemory;
using spark::rhi::Device;
using spark::rhi::GraphicsPipelineInfo;
using spark::rhi::SwapchainRenderPassType;

struct Vertex
{
    float position[2];
    float color[3];
};

constexpr std::array<Vertex, 4> kVertices{{
    {{-0.5F, -0.5F}, {1.0F, 0.0F, 0.0F}},
    {{0.5F, -0.5F}, {0.0F, 1.0F, 0.0F}},
    {{0.5F, 0.5F}, {0.0F, 0.0F, 1.0F}},
    {{-0.5F, 0.5F}, {1.0F, 1.0F, 0.0F}},
}};

constexpr std::array<std::uint16_t, 6> kIndices{0, 1, 2, 2, 3, 0};

constexpr std::array<VkVertexInputBindingDescription, 1> kVertexBindings{{
    {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX},
}};

constexpr std::array<VkVertexInputAttributeDescription, 2> kVertexAttributes{{
    {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, color)},
}};

class IndexedQuadSampleApp final : public spark::application::Application
{
public:
    ~IndexedQuadSampleApp() override
    {
        if(m_vertexBuffer || m_indexBuffer)
            GetWSI().GetDevice().WaitIdle();
    }

    std::string GetName() override { return "Spark Sample: Indexed Quad"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool RenderFrame(double, double) override
    {
        auto& device = GetWSI().GetDevice();
        if(!InitResources(device))
            return false;

        auto pass               = device.GetSwapchainRenderPassInfo(SwapchainRenderPassType::ColorOnly);
        pass.clearColorValue[0] = VkClearColorValue{.float32 = {0.04F, 0.04F, 0.04F, 1.0F}};

        const GraphicsPipelineInfo pipelineInfo{
            .vertexSpirv      = m_vertexSpirv,
            .fragmentSpirv    = m_fragmentSpirv,
            .vertexEntry      = "VSMain",
            .fragmentEntry    = "PSMain",
            .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cullMode         = VK_CULL_MODE_NONE,
            .vertexBindings   = kVertexBindings,
            .vertexAttributes = kVertexAttributes,
        };

        const auto* pipeline = device.RequestGraphicsPipeline(pass, pipelineInfo);
        if(!pipeline)
            return false;

        auto cmd = device.RequestCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;

        const bool recorded = cmd->BindGraphicsPipeline(*pipeline) && cmd->SetViewportAndScissor(pass.renderArea)
                              && cmd->BindVertexBuffer(0, *m_vertexBuffer, 0)
                              && cmd->BindIndexBuffer(*m_indexBuffer, 0, VK_INDEX_TYPE_UINT16)
                              && cmd->DrawIndexed(static_cast<uint32_t>(kIndices.size()));

        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

private:
    bool InitResources(Device& device)
    {
        if(m_vertexBuffer && m_indexBuffer)
            return true;

        if(!spark::utils::ReadFile("shaders/indexed_quad_VSMain.vert.spv", m_vertexSpirv)
           || !spark::utils::ReadFile("shaders/indexed_quad_PSMain.frag.spv", m_fragmentSpirv))
            return false;

        m_vertexBuffer = device.CreateBuffer(
            BufferInfo{
                .size   = sizeof(kVertices),
                .usage  = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                .memory = BufferMemory::HostVisible,
            },
            std::as_bytes(std::span{kVertices}));
        if(!m_vertexBuffer)
            return false;

        m_indexBuffer = device.CreateBuffer(
            BufferInfo{
                .size   = sizeof(kIndices),
                .usage  = VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                .memory = BufferMemory::HostVisible,
            },
            std::as_bytes(std::span{kIndices}));
        return static_cast<bool>(m_indexBuffer);
    }

    BufferHandle          m_vertexBuffer;
    BufferHandle          m_indexBuffer;
    std::vector<uint32_t> m_vertexSpirv;
    std::vector<uint32_t> m_fragmentSpirv;
};

int SparkMain(int, char**)
{
    IndexedQuadSampleApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)