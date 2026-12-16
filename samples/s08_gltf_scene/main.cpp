#include <utility>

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

    std::string GetName() override { return "Spark Sample: glTF normals"; }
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

        auto projection = glm::perspectiveRH_ZO(glm::radians(61.9f), float(extent.width) / float(extent.height), 0.1f, 100.f);
        projection[1][1] *= -1.f;
        const render::RenderView view{projection * glm::lookAtRH(glm::vec3(0, 2.4f, 7), glm::vec3(0), glm::vec3(0, 1, 0)),
                                      render::ShadingMode::WorldNormal};

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;
        const bool recorded = m_renderer.Render(*cmd, pass, *m_scene, view);
        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

private:
    bool InitResources(rhi::Device& device)
    {
        m_initializedDevice = &device;
        scene::PrefabData data;
        scene::Prefab     prefab;
        if(!asset::ImportGLTF("models/wedge.glb", data) || data.meshes.empty() || !m_scenes.RegisterPrefab(std::move(data), prefab))
            return false;
        m_scene    = m_scenes.CreateScene();
        auto left  = m_scene->Instantiate(prefab);
        auto right = m_scene->Instantiate(prefab);
        if(!left || !right)
            return false;
        left.get_mut<scene::TransformComponent>().translation.x = -1.5f;
        auto& trs                                               = right.get_mut<scene::TransformComponent>();
        trs.translation.x                                       = 1.5f;
        trs.rotation = glm::angleAxis(glm::radians(35.f), glm::vec3(0, 1, 0));
        trs.scale    = {1.2f, 0.8f, 1.f};
        m_scene->UpdateTransforms();
        return m_renderer.Init(device) && m_renderer.PrepareResources(m_scenes.GetMeshStorage());
    }

    rhi::Device*         m_initializedDevice = nullptr;
    scene::SceneSystem   m_scenes;
    scene::Scene*        m_scene = nullptr;
    render::RenderSystem m_renderer;
};

int SparkMain(int, char**)
{
    SceneApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
