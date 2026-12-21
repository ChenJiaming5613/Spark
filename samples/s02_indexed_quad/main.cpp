#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "application/application.h"
#include "rhi/buffer.h"
#include "rhi/command_buffer.h"
#include "rhi/fence.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/wsi.h"
#include "utils/file.h"

namespace {

using spark::rhi::BackbufferRenderPassType;
using spark::rhi::BufferCreateInfo;
using spark::rhi::BufferHandle;
using spark::rhi::BufferMemoryType;
using spark::rhi::CommandBuffer;
using spark::rhi::Device;
using spark::rhi::FenceHandle;
using spark::rhi::GraphicsPipelineDesc;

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
        if(m_vertexBuffer || m_indexBuffer || m_vertexStaging || m_indexStaging)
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

        auto renderPassInfo               = device.GetBackbufferRenderPassInfo(BackbufferRenderPassType::ColorOnly);
        renderPassInfo.clearColorValue[0] = VkClearColorValue{.float32 = {0.04F, 0.04F, 0.04F, 1.0F}};

        const GraphicsPipelineDesc pipelineDesc{
            .vertexSpirv      = m_vertexSpirv,
            .fragmentSpirv    = m_fragmentSpirv,
            .vertexEntry      = "VSMain",
            .fragmentEntry    = "PSMain",
            .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cullMode         = VK_CULL_MODE_NONE,
            .vertexBindings   = kVertexBindings,
            .vertexAttributes = kVertexAttributes,
        };

        auto pipeline = device.RequestGraphicsPipeline(renderPassInfo, pipelineDesc);
        if(pipeline == nullptr)
            return false;

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(renderPassInfo))
            return false;

        cmd->BindGraphicsPipeline(*pipeline);
        cmd->BindVertexBuffer(0, *m_vertexBuffer, 0);
        cmd->BindIndexBuffer(*m_indexBuffer, 0, VK_INDEX_TYPE_UINT16);
        cmd->DrawIndexed(kIndices.size());

        cmd->EndRenderPass();
        return device.Submit(cmd);
    }

private:
    bool InitResources(Device& device)
    {
        if(m_vertexBuffer && m_indexBuffer)
            return true;

        if(!spark::utils::ReadFile("shaders/indexed_quad_VSMain.vert.spv", m_vertexSpirv)
           || !spark::utils::ReadFile("shaders/indexed_quad_PSMain.frag.spv", m_fragmentSpirv))
            return false;

        m_vertexStaging = device.CreateBuffer(BufferCreateInfo{
            .size       = sizeof(kVertices),
            .usage      = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            .memoryType = BufferMemoryType::HostVisible,
        });
        m_indexStaging  = device.CreateBuffer(BufferCreateInfo{
            .size       = sizeof(kIndices),
            .usage      = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            .memoryType = BufferMemoryType::HostVisible,
        });
        if(!m_vertexStaging || !m_indexStaging || !m_vertexStaging->WriteHostData(0, std::as_bytes(std::span{kVertices}))
           || !m_indexStaging->WriteHostData(0, std::as_bytes(std::span{kIndices})))
            return false;

        m_vertexBuffer = device.CreateBuffer(BufferCreateInfo{
            .size       = sizeof(kVertices),
            .usage      = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            .memoryType = BufferMemoryType::DeviceLocal,
        });
        m_indexBuffer  = device.CreateBuffer(BufferCreateInfo{
            .size       = sizeof(kIndices),
            .usage      = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            .memoryType = BufferMemoryType::DeviceLocal,
        });
        if(!m_vertexBuffer || !m_indexBuffer)
            return false;

        auto        uploadCmd = device.AllocateCommandBuffer();
        FenceHandle uploadDoneFence;
        if(!uploadCmd || !RecordGeometryUpload(*uploadCmd) || !device.Submit(uploadCmd, &uploadDoneFence)
           || !uploadDoneFence || !uploadDoneFence->WaitFence())
            return false;

        m_vertexStaging.Reset();
        m_indexStaging.Reset();
        return true;
    }

    bool RecordGeometryUpload(CommandBuffer& cmd) const
    {
        return cmd.CopyBuffer(*m_vertexStaging, *m_vertexBuffer, 0, 0, sizeof(kVertices))
               && cmd.CopyBuffer(*m_indexStaging, *m_indexBuffer, 0, 0, sizeof(kIndices))
               && cmd.BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                    VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT, *m_vertexBuffer, 0, VK_WHOLE_SIZE)
               && cmd.BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                    VK_ACCESS_INDEX_READ_BIT, *m_indexBuffer, 0, VK_WHOLE_SIZE);
    }

    BufferHandle          m_vertexStaging;
    BufferHandle          m_indexStaging;
    BufferHandle          m_vertexBuffer;
    BufferHandle          m_indexBuffer;
    std::vector<uint32_t> m_vertexSpirv;
    std::vector<uint32_t> m_fragmentSpirv;
};

int SparkMain(int argc, char** argv)
{
    IndexedQuadSampleApp app;
    return app.Run(argc, argv) ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)