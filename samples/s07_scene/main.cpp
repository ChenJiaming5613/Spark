#include <array>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "application/application.h"
#include "render/render_system.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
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
        const render::RenderView view{projection * glm::lookAtRH(glm::vec3(0, 2.4f, 10), glm::vec3(0), glm::vec3(0, 1, 0)),
                                      render::ShadingMode::VertexColor};

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;
        const bool recorded = m_renderSystem.Render(*cmd, pass, view);
        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

private:
    bool InitResources(rhi::Device& device)
    {
        m_initializedDevice = &device;
        if(!m_renderSystem.Init(device))
            return false;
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
        return m_renderSystem.LoadScene(m_scene);
    }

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
