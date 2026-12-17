#include <array>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "application/application.h"
#include "render/render_system.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "rhi/graphics_pipeline.h"
#include "utils/file.h"
#include "scene/scene.h"
#include "scene/scene_components.h"

namespace {

using namespace spark;

scene::GeometryData MakeCube()
{
    constexpr std::array positions{
        glm::vec3{-0.85f, -0.85f, -0.85f}, glm::vec3{0.85f, -0.85f, -0.85f}, glm::vec3{0.85f, 0.85f, -0.85f},
        glm::vec3{-0.85f, 0.85f, -0.85f},  glm::vec3{-0.85f, -0.85f, 0.85f}, glm::vec3{0.85f, -0.85f, 0.85f},
        glm::vec3{0.85f, 0.85f, 0.85f},    glm::vec3{-0.85f, 0.85f, 0.85f},
    };
    struct Face
    {
        std::array<uint32_t, 4> corners;
        glm::vec3               normal;
        glm::vec4               color;
    };
    constexpr std::array faces{
        Face{{4, 5, 6, 7}, {0, 0, 1}, {0.22f, 0.65f, 0.94f, 1}},
        Face{{1, 0, 3, 2}, {0, 0, -1}, {0.25f, 0.38f, 0.84f, 1}},
        Face{{0, 4, 7, 3}, {-1, 0, 0}, {0.90f, 0.30f, 0.23f, 1}},
        Face{{5, 1, 2, 6}, {1, 0, 0}, {0.80f, 0.38f, 0.12f, 1}},
        Face{{7, 6, 2, 3}, {0, 1, 0}, {0.87f, 0.72f, 0.25f, 1}},
        Face{{0, 1, 5, 4}, {0, -1, 0}, {0.26f, 0.64f, 0.40f, 1}},
    };
    std::array<render::Vertex, faces.size() * 4> vertices;
    std::array<uint32_t, faces.size() * 6>       indices;
    for(uint32_t i = 0; i < faces.size(); ++i)
    {
        const auto&    face = faces[i];
        const uint32_t base = i * 4;
        for(uint32_t corner = 0; corner < face.corners.size(); ++corner)
            vertices[base + corner] = {.position = positions[face.corners[corner]], .normal = face.normal, .color = face.color};
        constexpr uint32_t quad[] = {0, 1, 2, 0, 2, 3};
        for(uint32_t index = 0; index < std::size(quad); ++index)
            indices[i * std::size(quad) + index] = base + quad[index];
    }
    return {"Cube", {vertices.begin(), vertices.end()}, {indices.begin(), indices.end()}};
}

class SceneApp final : public application::Application
{
public:
    ~SceneApp() override
    {
        if(m_initializedDevice)
            m_initializedDevice->WaitIdle();
    }

    std::string GetName() override { return "Spark Sample: Scene"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool RenderFrame(double, double elapsedSeconds) override
    {
        auto& device = GetWSI().GetDevice();
        if(!m_initializedDevice && !InitResources(device))
            return false;

        const auto time                                          = static_cast<float>(elapsedSeconds);
        m_pivot.get_mut<scene::TransformComponent>().rotation    = glm::angleAxis(time, glm::vec3(0, 1, 0));
        m_cubes[1].get_mut<scene::TransformComponent>().rotation = glm::angleAxis(2.f * time, glm::vec3(1, 0, 0));
        m_scene.UpdateTransforms();

        auto       pass   = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        const auto extent = pass.renderArea.extent;
        if(!extent.width || !extent.height)
            return false;
        pass.clearColorValue[0]     = VkClearColorValue{.float32 = {0.04f, 0.04f, 0.04f, 1.f}};
        pass.clearDepthStencilValue = {1.f, 0};

        auto projection = glm::perspectiveRH_ZO(glm::radians(50.f), float(extent.width) / float(extent.height), 0.1f, 100.f);
        projection[1][1] *= -1.f;
        const auto viewProjection = projection * glm::lookAtRH(glm::vec3(0, 2.4f, 10), glm::vec3(0), glm::vec3(0, 1, 0));
        const auto                      slot  = device.GetFrameId() % m_frames.size();
        const auto&                     frame = m_frames[slot];
        const rhi::GraphicsPipelineDesc desc{
            .vertexSpirv      = m_vertex,
            .fragmentSpirv    = m_fragment,
            .vertexEntry      = "VSMain",
            .fragmentEntry    = "PSMain",
            .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .cullMode         = VK_CULL_MODE_NONE,
            .depthTestEnable  = true,
            .depthWriteEnable = true,
            .vertexBindings   = std::span{&kBinding, 1},
            .vertexAttributes = kAttributes,
            .pipelineLayout   = m_layout,
        };
        const auto pipeline = device.RequestGraphicsPipeline(pass, desc);
        auto       cmd      = device.AllocateCommandBuffer();
        if(!pipeline || !frame.camera->WriteHostData(0, std::as_bytes(std::span{&viewProjection, 1})) || !cmd
           || !cmd->BeginRenderPass(pass))
            return false;
        bool recorded = cmd->BindGraphicsPipeline(*pipeline) && cmd->SetViewportAndScissor(pass.renderArea)
                        && cmd->BindDescriptorSet(0, *frame.set) && cmd->BindVertexBuffer(0, m_geometry->GetVertexBuffer(), 0)
                        && cmd->BindIndexBuffer(m_geometry->GetIndexBuffer(), 0, m_geometry->GetIndexType());
        for(auto entity : m_cubes)
        {
            const auto& matrix = entity.get<scene::WorldTransformComponent>().matrix;
            const auto* mesh   = m_scene.GetResourceStorage().GetMesh(entity.get<scene::StaticMeshComponent>().mesh);
            recorded = recorded && mesh
                       && cmd->PushConstants(VK_SHADER_STAGE_VERTEX_BIT, 0, std::as_bytes(std::span{&matrix, 1}))
                       && cmd->DrawIndexed(mesh->indexCount, 1, mesh->firstIndex, mesh->vertexOffset, 0);
        }
        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

private:
    bool InitResources(rhi::Device& device)
    {
        m_initializedDevice = &device;
        if(!m_renderSystem.Init(device))
            return false;
        constexpr VkDescriptorSetLayoutBinding cameraBinding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                                                             VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        constexpr VkPushConstantRange          modelRange{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4)};
        const auto* cameraLayout = device.RequestDescriptorSetLayout(std::span{&cameraBinding, 1});
        if(!cameraLayout || !utils::ReadFile("shaders/default_VSMain.vert.spv", m_vertex)
           || !utils::ReadFile("shaders/default_PSMain.frag.spv", m_fragment))
            return false;
        m_layout = device.RequestPipelineLayout(std::span{&cameraLayout, 1}, std::span{&modelRange, 1});
        if(!m_layout)
            return false;
        m_frames.resize(device.GetFrameContextCount());
        for(auto& frame : m_frames)
        {
            frame.camera =
                device.CreateBuffer({sizeof(glm::mat4), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, rhi::BufferMemoryType::HostVisible});
            frame.set = device.AllocateDescriptorSet(*cameraLayout);
            if(!frame.camera || !frame.set || !frame.set->WriteUniformBuffer(0, *frame.camera, 0, sizeof(glm::mat4)))
                return false;
        }
        auto&      storage  = m_scene.GetResourceStorage();
        auto       data     = MakeCube();
        const auto count    = static_cast<uint32_t>(data.indices.size());
        const auto geometry = storage.AddGeometry(std::move(data));
        const auto cube     = storage.AddMesh({"Cube", geometry, 0, count});
        if(!cube.IsValid())
            return false;
        m_pivot = m_scene.CreateEntity();
        if(!m_pivot)
            return false;

        for(size_t i = 0; i < m_cubes.size(); ++i)
        {
            auto& node = m_cubes[i];
            node       = m_scene.CreateEntity(m_pivot);
            if(!node)
                return false;
            node.get_mut<scene::TransformComponent>().translation.x = 2.35f * (static_cast<float>(i) - 1.f);
            node.set(scene::StaticMeshComponent{cube});
        }
        const auto* source = storage.GetGeometry(geometry);
        m_geometry         = m_renderSystem.CreateGeometry({source->vertices, source->indices});
        return bool(m_geometry);
    }

    static constexpr VkVertexInputBindingDescription   kBinding{0, sizeof(scene::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    static constexpr VkVertexInputAttributeDescription kAttributes[]{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(scene::Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(scene::Vertex, color)},
    };
    struct Frame
    {
        rhi::BufferHandle        camera;
        rhi::DescriptorSetHandle set;
    };
    const rhi::PipelineLayout*   m_layout = nullptr;
    std::vector<uint32_t>        m_vertex, m_fragment;
    std::vector<Frame>           m_frames;
    render::GeometryGpuHandle    m_geometry;
    rhi::Device*                 m_initializedDevice = nullptr;
    scene::Scene                 m_scene;
    render::RenderSystem         m_renderSystem;
    flecs::entity                m_pivot;
    std::array<flecs::entity, 3> m_cubes;
};

int SparkMain(int, char**)
{
    SceneApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
