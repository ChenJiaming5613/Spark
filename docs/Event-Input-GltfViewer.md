# Spark 输入订阅与 glTF Viewer

## 模块边界

| Target | 职责与依赖 |
|---|---|
| `spark_event` | 仅使用标准库。按事件精确类型在主线程分发，支持 RAII 订阅与延迟队列。 |
| `spark_input` | 依赖 Event 和 Math。收集设备事件，过滤 UI，维护按键、触摸、焦点及虚拟摇杆。 |
| `spark_camera_input` | 订阅过滤后的帧状态，输出相机控制意图。相机更新顺序由调用者决定。 |
| `spark_application` | 持有事件管理器和输入跟踪器，负责平台、文件、WSI 和帧循环。 |
| `spark_application_gltf_viewer` | 可选的场景应用基类。组合 Scene、Asset、RenderSystem、相机和 UI。基础样例不链接此目标。 |

## 从查询迁移到订阅

输入头文件从 `event/` 迁到 `input/`，命名空间为 `spark::input`。订阅句柄仍属于 `spark::event`。删除 `Application::GetInputState()` 和 `InputTracker::GetState()`。一次性操作订阅 KeyEvent 等离散事件，持续操作订阅 InputStateEvent。

```cpp
// 在 Application 派生类内声明，先定义业务数据，再定义订阅。
bool m_forward = false;
spark::event::EventSubscription m_subscription =
    GetEventManager().Subscribe<spark::input::InputStateEvent>(
        [this](const auto& frame) {
            m_forward = frame.state.IsKeyDown(spark::input::Key::W);
        });
```

每个正常逻辑帧结束输入处理时同步发布一次状态。关闭路径释放持有的输入，不再发布新帧状态。状态引用与触摸 span 只在回调内借用，禁止将 InputStateEvent 入队。保存订阅句柄，确保管理器最后销毁。捕获 this 的相机输入适配器禁止复制和移动。

FlyCameraControllerInput 按事件生成独立的 CameraControlInput。Viewer 在分发完成后协调相对鼠标模式，只有平台报告锁定成功才允许键鼠漫游。禁用漫游时释放锁定。控制器和场景更新均不在事件回调中运行。

## Viewer 生命周期

1. 首帧 WSI 就绪后创建场景、ImGui 平台适配器并初始化 RenderSystem。OnInit 可多次调用 LoadGltf，默认读取文件指定的场景，也可以传场景索引。每次返回独立的根 Entity，失败返回空 Entity。Sample 负责检查并传播错误。
2. OnInit 成功后统一更新变换、上传场景并释放 CPU 资源副本。当前只支持初始化期导入。运行期可以修改变换、灯光和已有资源的实例。加载新资源需要另行设计增量上传。
3. 每帧先准备 UI。启用 UI 时绘制默认相机面板并调用 OnUI。自定义交互窗口在 ImGui::Begin 后、End 前调用 spark::render::ImGuiLayer::RegisterCurrentWindow()，使鼠标和触摸参与命中检测。
4. 输入过滤和事件分发完成后更新默认相机，漫游步长上限为 0.1 秒。OnUpdate 接收帧时长与累计秒数，可以覆盖相机、编辑实体。随后更新场景变换并绘制摇杆。
5. Viewer 分配命令缓冲并调用 OnRender，此时尚未开启 RenderPass。可先录制自定义 Pass，再调用 RenderScene(cmd, view) 一次完成默认场景与 UI。每个自定义 Pass 由调用者配对结束。Viewer 统一 Submit。使用 UI 时必须完成默认渲染以结束 UI 帧。
6. 进入过 OnInit 的实例在退出时先等待 GPU 空闲，再调用一次 OnShutdown，包括 OnInit 返回 false 和帧中途失败。清理逻辑应兼容部分初始化。命令行帮助、参数错误等未进入初始化的路径不调用该钩子。RenderSystem 先于借用的平台和场景销毁。

## 验证

运行两种 Linux 配置的 CTest。独立检查事件目标无需输入库即可链接，输入测试覆盖按键、触摸、捕获、锁定失败与关闭顺序。使用内置 glTF 夹具验证多次导入、UI、回调次序与失败清理。使用同一版本的 Sponza 在相同 Vulkan 驱动、帧号和分辨率下对比重构前后的截图。

## 新建 Viewer 样例

在独立样例目录创建 CMakeLists.txt，在根目录用 add_subdirectory 引入。Viewer 辅助函数复用普通应用的入口和平台部署，并为目标编译、部署默认前向着色器。模型由开发者放入仓库的 assets/models 目录。

```cmake
add_spark_gltf_viewer(my_viewer main.cpp)
add_spark_assets(my_viewer models)
```

下面的 main.cpp 将两个模型加载到同一场景中。第一个使用文件默认场景，第二个选择场景 0。根实体的变换影响该实例的全部子节点。

```cpp
#include "application/gltf_viewer_application.h"
#include "render/ui/imgui_layer.h"
#include <imgui.h>

class Viewer final : public spark::application::GltfViewerApplication
{
protected:
    bool OnInit() override
    {
        if (!LoadGltf("models/room.gltf"))
            return false;
        m_lamp = LoadGltf("models/lamp.glb", 0);
        return m_lamp.is_valid();
    }

    void OnUI() override
    {
        const bool visible = ImGui::Begin("Placement");
        spark::render::ImGuiLayer::RegisterCurrentWindow();
        if (visible)
            ImGui::SliderFloat("X", &m_x, -5.F, 5.F);
        ImGui::End();
    }

    void OnUpdate(float, double) override
    {
        m_lamp.get_mut<spark::scene::TransformComponent>().translation.x = m_x;
    }

private:
    flecs::entity m_lamp;
    float m_x = 1.F;
};

int UserMain(int argc, char** argv)
{
    Viewer app;
    return app.Run(argc, argv) ? 0 : 1;
}

SPARK_APPLICATION_MAIN(UserMain)
```

默认相机位于 (0, 0, 3)，不根据包围盒自动对焦。在 OnInit 中可用 GetCamera().LookAt 调整初始视角，该视角也用作面板复位位置。若场景未提供方向光，Viewer 沿用 S08 的两盏默认光源，避免无环境光的材质全黑。若需定制灯光，在 OnInit 中自行创建带 DirectionalLightComponent 的实体。

SetCameraPanelEnabled(false) 隐藏默认面板，SetCameraControllerEnabled(false) 停用漫游和摇杆绘制。自定义 UI 仍然独立可用。Window 使用 SDL3，Headless 在指定 --ui 时才调用 OnUI。GetScene()、GetRenderSystem() 等接口在 OnInit 至 OnShutdown 期间使用。

### 多 Pass 扩展

```cpp
bool OnRender(spark::rhi::CommandBuffer& cmd,
              const spark::render::RenderView& view) override
{
    // 在这里录制并结束自定义前置 Pass。
    return RenderScene(cmd, view);
}
```

如果自行替代默认 Pass，启用 UI 时需在兼容的 ColorDepth Pass 中调用 GetRenderSystem().Render 完成本帧 UI。RenderSystem 每帧只接受一次 Render。不要在回调中重复 Submit。窗口和无窗口使用同一套回调。

### 本地验收

```sh
cmake --preset linux-headless-debug -DBUILD_TESTING=ON
cmake --build --preset linux-headless-debug --target spark_event_tests spark_input_tests spark_tests
ctest --test-dir build/linux/headless_debug -R '^spark_(event_|input_)?tests$' --output-on-failure
```

上述测试不需要外部模型。准备好 README 中的 Sponza 后可再执行以下命令。

```sh
cmake --build --preset linux-headless-debug --target spark_s08_gltf_scene
cd build/linux/headless_debug/samples/s08_gltf_scene
./spark_s08_gltf_scene --capture-frame 3 --output scene.png
./spark_s08_gltf_scene --capture-frame 3 --output scene-ui.png --ui
```
