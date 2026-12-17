#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "application/application.h"
#include "asset/gltf_importer.h"
#include "render/render_system.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "scene/scene_system.h"
#include "scene/scene_components.h"

namespace {

using namespace spark;

class SceneApp final : public application::Application
{
public:
    ~SceneApp() override
    {
        if(m_initializedDevice)
            m_initializedDevice->WaitIdle();
    }

    std::string GetName() override { return "Spark Sample: DamagedHelmet Forward PBR"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool RenderFrame(double, double) override
    {
        auto& device = GetWSI().GetDevice();
        if(!m_initializedDevice && !InitResources(device))
            return false;

        auto       pass   = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        const auto extent = pass.renderArea.extent;
        if(!extent.width || !extent.height)
            return false;
        pass.clearColorValue[0]     = VkClearColorValue{.float32 = {0.04f, 0.04f, 0.04f, 1.f}};
        pass.clearDepthStencilValue = {1.f, 0};

        auto projection = glm::perspectiveRH_ZO(glm::radians(39.f), float(extent.width) / float(extent.height), 0.1f, 100.f);
        projection[1][1] *= -1.f;
        const glm::vec3 eye(1.12f, -1.08f, 2.85f);
        const render::RenderView view{projection * glm::lookAtRH(eye, glm::vec3(0.14f, -0.10f, 0), glm::vec3(0, 1, 0)), eye};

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
        m_initializedDevice  = &device;
        constexpr auto path  = "glTF-Sample-Assets/Models/DamagedHelmet/glTF/DamagedHelmet.gltf";
        auto*          scene = m_sceneSystem.CreateScene();
        if(!scene || !asset::ImportGLTF(*scene, path))
            return false;
        for(const auto& direction : {glm::vec3(-0.7F, -0.4F, -1.F), glm::vec3(0.8F, 0.5F, -0.4F)})
        {
            auto light = scene->CreateEntity();
            if(!light)
                return false;
            light.set(scene::DirectionalLightComponent{{1.F, 1.F, 1.F}, direction.x < 0 ? 4.F : 1.5F});
            light.get_mut<scene::TransformComponent>().rotation =
                glm::quatLookAtRH(glm::normalize(direction), glm::vec3(0, 1, 0));
        }
        scene->UpdateTransforms();
        if(!m_renderSystem.Init(device) || !m_renderSystem.LoadScene(*scene))
            return false;
        scene->ReleaseCpuData();
        return true;
    }

    rhi::Device*         m_initializedDevice = nullptr;
    scene::SceneSystem   m_sceneSystem;
    render::RenderSystem m_renderSystem;
};

int SparkMain(int, char**)
{
    SceneApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
