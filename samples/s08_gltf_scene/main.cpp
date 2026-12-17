#include <algorithm>
#include <cmath>
#include <optional>

#include <glm/gtc/quaternion.hpp>

#include <SDL3/SDL.h>

#include <imgui.h>

#include "application/application.h"
#include "application/run_config.h"
#include "application/wsi_platform_headless.h"
#include "application/wsi_platform_sdl3.h"
#include "asset/gltf_importer.h"
#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"
#include "render/render_system.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "scene/scene_system.h"
#include "scene/scene_components.h"
#include "ui/imgui_layer.h"

namespace {

using namespace spark;

constexpr const char* kFlyHelp = "RMB + WASD/QE; touch: left half joystick, right half look";

struct UiRect
{
    float minX = 0.F;
    float minY = 0.F;
    float maxX = 0.F;
    float maxY = 0.F;
};

bool Contains(const UiRect& rect, float x, float y)
{
    return x >= rect.minX && x <= rect.maxX && y >= rect.minY && y <= rect.maxY;
}

class S08Platform final : public application::WSIPlatformSDL3
{
public:
    explicit S08Platform(ui::ImGuiLayer* imguiLayer)
        : m_imguiLayer(imguiLayer)
    {
    }

protected:
    void OnSdlEvent(const SDL_Event& event) override
    {
        if(m_imguiLayer)
            m_imguiLayer->ProcessEvent(event);
    }

private:
    ui::ImGuiLayer* m_imguiLayer = nullptr;
};

const application::TouchPoint* FindTouch(const std::vector<application::TouchPoint>& touches, uint32_t fingerId)
{
    for(const auto& touch : touches)
    {
        if(touch.id == fingerId)
            return &touch;
    }
    return nullptr;
}

class SceneApp final : public application::Application
{
public:
    SceneApp()
    {
        m_camera.LookAt({1.12F, -1.08F, 2.85F}, {0.14F, -0.10F, 0.F});
        m_camera.SetPerspective({glm::radians(39.F), 0.1F, 100.F});
        m_flyCameraController.SetHomeView(m_camera.GetPosition(), m_camera.GetRotation());
    }

    ~SceneApp() override
    {
        // Let every submitted frame finish before ImGuiLayer::Shutdown() destroys the
        // buffers, descriptors, samplers and pipelines that those commands still reference.
        if(m_initializedDevice)
            m_initializedDevice->WaitIdle();
        m_imguiLayer.Shutdown();
    }

    std::string GetName() override { return "Spark Sample: DamagedHelmet Forward PBR"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    std::unique_ptr<rhi::WSIPlatform> CreateWSIPlatform(const application::RunConfig& config) override
    {
        if(config.wsiPlatformType == application::WSIPlatformType::Headless)
            return std::make_unique<application::WSIPlatformHeadless>();
        return std::make_unique<S08Platform>(&m_imguiLayer);
    }

    bool RenderFrame(double deltaTime, double) override
    {
        auto& device = GetWSI().GetDevice();
        if(!m_initializedDevice && !InitResources(device))
            return false;

        auto windowInput = GetWindowInput();
        if(windowInput.keyboardFocused && windowInput.rightMousePressed && windowInput.rightMouseDown && !windowInput.relativeMouseEnabled)
        {
            const bool captured = SetRelativeMouseMode(true);
            windowInput         = GetWindowInput();
            if(!captured)
                windowInput.relativeMouseEnabled = false;
        }

        auto*          platform       = dynamic_cast<application::WSIPlatformSDL3*>(&GetWSI().GetWSIPlatform());
        const uint32_t viewportWidth  = platform ? platform->GetSurfaceWidth() : 0;
        const uint32_t viewportHeight = platform ? platform->GetSurfaceHeight() : 0;

        if(m_imguiLayer.IsInitialized())
        {
            m_imguiLayer.NewFrame();
            DrawUi();
        }

        using application::Key;
        const auto axis = [&](Key positive, Key negative) {
            return float(windowInput.IsKeyDown(positive)) - float(windowInput.IsKeyDown(negative));
        };

        camera::TouchJoystickInput joystick;
        glm::vec2                  touchLookDelta{0.F};
        if(viewportWidth != 0 && viewportHeight != 0)
        {
            const auto& touches = windowInput.touches;
            if(m_stickFinger && FindTouch(touches, *m_stickFinger) == nullptr)
                m_stickFinger.reset();
            if(m_lookFinger && FindTouch(touches, *m_lookFinger) == nullptr)
                m_lookFinger.reset();

            for(const auto& touch : touches)
            {
                if(touch.startedOverUi || touch.id == m_stickFinger || touch.id == m_lookFinger)
                    continue;
                const bool leftHalf = touch.position.x < 0.5F * static_cast<float>(viewportWidth);
                if(leftHalf && !m_stickFinger)
                {
                    m_stickFinger = touch.id;
                    // SDL reports the landing position on FINGER_DOWN; later frames still know the down point.
                    m_stickDownPosition = touch.started ? touch.position : touch.position - touch.delta;
                }
                else if(!leftHalf && !m_lookFinger)
                {
                    m_lookFinger = touch.id;
                }
            }

            if(m_lookFinger)
            {
                if(const auto* touch = FindTouch(touches, *m_lookFinger))
                    touchLookDelta = touch->delta;
            }
            if(m_stickFinger)
            {
                if(const auto* touch = FindTouch(touches, *m_stickFinger))
                {
                    joystick.active       = true;
                    joystick.downPosition = m_stickDownPosition;
                    joystick.position     = touch->position;
                }
            }
        }

        const camera::CameraControlInput input{
            .move       = {axis(Key::D, Key::A), axis(Key::E, Key::Q), axis(Key::W, Key::S)},
            .lookDelta  = {windowInput.mouseDeltaX, windowInput.mouseDeltaY},
            .wheelDelta = windowInput.wheelDeltaY,
            .active     = windowInput.keyboardFocused && windowInput.rightMouseDown && windowInput.relativeMouseEnabled,
            .boost      = windowInput.IsKeyDown(Key::LeftShift) || windowInput.IsKeyDown(Key::RightShift),
            .viewportSize    = {static_cast<float>(viewportWidth), static_cast<float>(viewportHeight)},
            .joystick        = joystick,
            .touchLookDelta  = touchLookDelta,
            .uiWantsKeyboard = m_imguiLayer.WantsKeyboard(),
        };
        m_flyCameraController.Update(m_camera, input, static_cast<float>(std::min(deltaTime, 0.1)));

        auto       pass   = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        const auto extent = pass.renderArea.extent;
        if(!extent.width || !extent.height)
            return false;
        pass.clearColorValue[0]     = VkClearColorValue{.float32 = {0.04f, 0.04f, 0.04f, 1.f}};
        pass.clearDepthStencilValue = {1.f, 0};

        const float              aspectRatio = float(extent.width) / float(extent.height);
        const render::RenderView view{
            .viewProjection = m_camera.GetProjectionMatrix(aspectRatio) * m_camera.GetViewMatrix(),
            .cameraPosition = m_camera.GetPosition(),
        };

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;
        const bool recorded = m_renderSystem.Render(*cmd, pass, view);
        if(m_imguiLayer.IsInitialized())
            m_imguiLayer.Render(cmd->GetCommandBuffer());
        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

private:
    bool InitResources(rhi::Device& device)
    {
        m_initializedDevice  = &device;
        constexpr auto path  = "glTF-Sample-Assets/Models/Sponza/glTF/Sponza.gltf";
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

        auto* platform = dynamic_cast<application::WSIPlatformSDL3*>(&GetWSI().GetWSIPlatform());
        if(platform)
        {
            platform->SetUiHitTest([this](float x, float y) { return Contains(m_panelRect, x, y); });
#if defined(__ANDROID__)
            m_flyCameraController.SetUsesTouch(true);
#endif
            auto pass = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
            if(!m_imguiLayer.Init(GetWSI().GetContext(), device, pass, platform->GetSdlWindow()))
                return false;
        }
        return true;
    }

    void DrawUi()
    {
        ImGui::SetNextWindowPos(ImVec2(16.F, 16.F), ImGuiCond_FirstUseEver);
        ImGui::Begin("MEngine", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        const ImVec2 windowPos  = ImGui::GetWindowPos();
        const ImVec2 windowSize = ImGui::GetWindowSize();
        m_panelRect             = {windowPos.x, windowPos.y, windowPos.x + windowSize.x, windowPos.y + windowSize.y};

        if(ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
        {
            float speed = m_flyCameraController.GetMoveSpeed();
            if(ImGui::SliderFloat("Move Speed", &speed, 0.1F, 50.F, "%.2f", ImGuiSliderFlags_Logarithmic))
                m_flyCameraController.SetMoveSpeed(speed);
            ImGui::SameLine();
            if(ImGui::Button("Reset"))
                m_flyCameraController.ResetView(m_camera);

            const glm::quat orientation = glm::normalize(m_camera.GetRotation());
            const glm::vec3 forward     = orientation * glm::vec3{0.F, 0.F, -1.F};
            const glm::vec3 right       = orientation * glm::vec3{1.F, 0.F, 0.F};
            const float     yaw         = glm::degrees(std::atan2(-right.z, right.x));
            const float     pitch       = glm::degrees(std::asin(glm::clamp(forward.y, -1.F, 1.F)));
            const glm::vec3 position    = m_camera.GetPosition();
            ImGui::Text("Position: %.2f %.2f %.2f", position.x, position.y, position.z);
            ImGui::Text("Yaw %.1f  Pitch %.1f", yaw, pitch);
            ImGui::TextDisabled("%s", kFlyHelp);
        }
        ImGui::End();

        if(m_flyCameraController.UsesTouch())
        {
            const auto&  stick = m_flyCameraController.GetJoystickState();
            ImDrawList*  draw  = ImGui::GetBackgroundDrawList();
            const ImVec2 center(stick.center.x, stick.center.y);
            const float  thickness = std::max(2.F, stick.radius * 0.04F);
            if(!stick.active)
            {
                draw->AddCircle(center, stick.radius, IM_COL32(255, 255, 255, 60), 48, thickness);
                draw->AddCircleFilled(center, stick.radius * 0.35F, IM_COL32(255, 255, 255, 40), 32);
            }
            else
            {
                draw->AddCircleFilled(center, stick.radius, IM_COL32(0, 0, 0, 50), 48);
                draw->AddCircle(center, stick.radius, IM_COL32(255, 255, 255, 150), 48, thickness);
                draw->AddCircleFilled(ImVec2(stick.knob.x, stick.knob.y), stick.radius * 0.35F, IM_COL32(255, 255, 255, 140), 32);
            }
        }
    }

    rhi::Device*                m_initializedDevice = nullptr;
    scene::SceneSystem          m_sceneSystem;
    render::RenderSystem        m_renderSystem;
    camera::PerspectiveCamera   m_camera;
    camera::FlyCameraController m_flyCameraController;
    ui::ImGuiLayer              m_imguiLayer;
    std::optional<uint32_t>     m_stickFinger;
    std::optional<uint32_t>     m_lookFinger;
    glm::vec2                   m_stickDownPosition{0.F};
    UiRect                      m_panelRect;
};

int SparkMain(int, char**)
{
#if defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");  // keep touch -> mouse so ImGui receives taps
#else
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");  // desktop: touch must not masquerade as mouse
#endif
    SceneApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
