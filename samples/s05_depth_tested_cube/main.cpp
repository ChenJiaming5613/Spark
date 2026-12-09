#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>

#include "application/application.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "rhi/graphics_pipeline.h"
#include "utils/file.h"

namespace {
namespace rhi = spark::rhi;

struct Vertex
{
    float position[3];
    float color[3];
};
struct Mesh
{
    std::array<Vertex, 24>   vertices;
    std::array<uint16_t, 36> indices;
};

// Split the corners per face so each face can have a uniform color.
constexpr Mesh MakeCube()
{
    constexpr float corners[8][3] = {
        {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}, {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
    };
    constexpr unsigned faces[6][4] = {
        {0, 1, 2, 3}, {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 0, 3, 7}, {4, 5, 1, 0}, {5, 4, 7, 6},
    };
    constexpr float colors[6][3] = {
        {0.9f, 0.18f, 0.12f}, {0.14f, 0.64f, 0.95f}, {1, 0.75f, 0.12f},
        {0.18f, 0.8f, 0.36f}, {0.72f, 0.25f, 0.88f}, {0.1f, 0.8f, 0.78f},
    };
    constexpr unsigned order[] = {0, 1, 2, 2, 3, 0};
    Mesh               mesh{};
    for(unsigned face = 0; face < 6; ++face)
    {
        for(unsigned j = 0; j < 4; ++j)
        {
            const auto& p               = corners[faces[face][j]];
            const auto& c               = colors[face];
            mesh.vertices[4 * face + j] = {{p[0], p[1], p[2]}, {c[0], c[1], c[2]}};
        }
        for(unsigned j = 0; j < 6; ++j)
            mesh.indices[6 * face + j] = static_cast<uint16_t>(4 * face + order[j]);
    }
    return mesh;
}
constexpr Mesh                              kCube         = MakeCube();
constexpr VkVertexInputBindingDescription   kBindings[]   = {{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX}};
constexpr VkVertexInputAttributeDescription kAttributes[] = {
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, color)},
};
static_assert(sizeof(glm::mat4) == 64);

class CubeApp final : public spark::application::Application
{
public:
    ~CubeApp() override
    {
        if(m_geometry || m_staging)
            GetWSI().GetDevice().WaitIdle();
    }
    std::string GetName() override { return "Spark Sample: Depth Tested Cube"; }
    uint32_t    GetDefaultWidth() override { return 800; }
    uint32_t    GetDefaultHeight() override { return 600; }

private:
    bool Init(rhi::Device& device)
    {
        if(!spark::utils::ReadFile("shaders/depth_cube_VSMain.vert.spv", m_vs)
           || !spark::utils::ReadFile("shaders/depth_cube_PSMain.frag.spv", m_ps))
            return false;

        constexpr VkPushConstantRange ranges[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 64}};
        m_layout                               = device.RequestPipelineLayout({}, ranges);
        if(!m_layout)
            return false;

        m_staging = device.CreateBuffer({sizeof(Mesh), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
        m_geometry = device.CreateBuffer({sizeof(Mesh), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                          rhi::BufferMemoryType::DeviceLocal});
        if(!m_geometry || !m_staging || !m_staging->WriteHostData(0, std::as_bytes(std::span{&kCube, 1})))
            return false;

        auto             cmd = device.AllocateCommandBuffer();
        rhi::FenceHandle done;
        if(!cmd || !cmd->CopyBuffer(*m_staging, *m_geometry, 0, 0, sizeof(Mesh))
           || !cmd->BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                  VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT, *m_geometry, 0, sizeof(Mesh))
           || !device.Submit(cmd, &done) || !done || !done->WaitFence())
            return false;
        m_staging.Reset();
        return true;
    }

    bool RenderFrame(double, double elapsedSeconds) override
    {
        auto& device = GetWSI().GetDevice();
        if(!m_geometry && !Init(device))
            return false;

        auto       pass   = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        const auto extent = pass.renderArea.extent;
        if(extent.width == 0 || extent.height == 0)
            return false;
        pass.clearDepthStencilValue = {1.f, 0};
        pass.clearColorValue[0]     = VkClearColorValue{.float32 = {0.025f, 0.035f, 0.055f, 1.f}};

        rhi::GraphicsPipelineDesc desc{};
        desc.vertexSpirv      = m_vs;
        desc.fragmentSpirv    = m_ps;
        desc.vertexEntry      = "VSMain";
        desc.fragmentEntry    = "PSMain";
        desc.vertexBindings   = kBindings;
        desc.vertexAttributes = kAttributes;
        desc.pipelineLayout   = m_layout;
        desc.cullMode         = VK_CULL_MODE_NONE;
        desc.depthTestEnable  = true;
        desc.depthWriteEnable = true;
        desc.depthCompareOp   = VK_COMPARE_OP_LESS;
        auto pipeline         = device.RequestGraphicsPipeline(pass, desc);
        if(!pipeline)
            return false;

        const float aspect     = static_cast<float>(extent.width) / static_cast<float>(extent.height);
        auto        projection = glm::perspectiveRH_ZO(glm::radians(50.f), aspect, 0.1f, 100.f);
        projection[1][1] *= -1.f;  // Spark uses positive-height Vulkan viewports.
        const auto view     = glm::lookAtRH(glm::vec3(0, 0, 5), glm::vec3(0), glm::vec3(0, 1, 0));
        auto       model    = glm::rotate(glm::mat4(1.f), float(elapsedSeconds * 0.65), glm::vec3(0, 1, 0));
        model               = glm::rotate(model, glm::radians(24.f), glm::vec3(1, 0, 0));
        const glm::mat4 mvp = projection * view * model;

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;
        const bool recorded = cmd->BindGraphicsPipeline(*pipeline) && cmd->SetViewportAndScissor(pass.renderArea)
                              && cmd->BindVertexBuffer(0, *m_geometry, offsetof(Mesh, vertices))
                              && cmd->BindIndexBuffer(*m_geometry, offsetof(Mesh, indices), VK_INDEX_TYPE_UINT16)
                              && cmd->PushConstants(VK_SHADER_STAGE_VERTEX_BIT, 0, std::as_bytes(std::span{&mvp, 1}))
                              && cmd->DrawIndexed(static_cast<uint32_t>(kCube.indices.size()));
        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

    rhi::BufferHandle          m_geometry, m_staging;
    const rhi::PipelineLayout* m_layout = nullptr;
    std::vector<uint32_t>      m_vs, m_ps;
};

int SparkMain(int, char**)
{
    CubeApp app;
    return app.Run() ? 0 : 1;
}
}  // namespace
SPARK_APPLICATION_MAIN(SparkMain)
