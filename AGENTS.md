# Spark — AGENTS.md

本文件适用于 Spark 仓库。工作前阅读目标模块、调用方、测试及适用的目录级 `AGENTS.md`。先检查工作树，保留用户已有改动。

## 1. 项目范围

- Spark 是轻量实时渲染框架，只使用 Vulkan，支持 Windows、Linux 和 Android。最低图形 API 目标为 Vulkan 1.1。
- 封装和接口设计优先参考 [Granite](https://github.com/Themaister/Granite)。沿用适合 Spark 的职责划分和核心流程，由用户决定接口调整、简化和优化。可以直接使用 Vulkan 类型和术语。
- 抽象应服务于当前场景。未经用户确认，不引入多后端接口、预留层或新的调度与资源管理机制。

## 2. AI 开发流程

1. **先调研。** 阅读 Spark 的现有接口与调用链，查看 Granite 对应模块的源码，核对职责、使用顺序和生命周期。指出参考位置及 Spark 拟做的调整。
2. **讨论接口。** 向用户提出接口草案，交代类型和函数签名、调用顺序、错误行为，以及涉及的所有权、GPU 同步和线程约束。由用户决定如何调整。
3. **确认后实现。** 用户确认公开接口前，可以调研、讨论和按要求撰写设计文档。用户已明确批准方案并要求实现，或明确要求按指定文档实现时，直接按约定修改代码、调用方和测试，无需逐项重复确认。仅要求撰写文档时不修改实现。已授权范围内的私有实现细节由开发者决定。
4. **变更接口要重新确认。** 实现或验证中发现需要更改接口，停止受影响的工作，说明原因、改动和影响，回到设计讨论。签名不变但外部可观察的语义改变，也属于接口变更。用户重新确认后继续受影响的部分。其他已授权且独立的工作可以继续。

## 3. Granite 模块迁移

- 按模块逐步迁移。每阶段先明确通过哪个用例验证核心流程，并把它跑通。例如窗口渲染先完成初始化、取图、录制清屏、提交、呈现与退出清理。
- 阅读 Granite 的关键调用链后实现 Spark 版本。保留正确性所需的同步、生命周期和清理逻辑。可选扩展、驱动兼容分支、统计和复杂调度等细节，按用户后续要求补齐。
- 简化或优化要说明解决的具体问题。复制上游代码时遵守其许可并保留必要声明。性能结论以实际测量为准。

## 4. 模块职责与依赖方向

下表给出目标边界。迁移时检查实际头文件、CMake 链接关系和调用方。现有代码与目标不一致时，只在本次授权范围内调整。

| 模块 | 职责与依赖 |
|---|---|
| `engine/base` · `spark_base` | 日志、哈希、侵入式引用计数。保持基础层独立。 |
| `engine/utils` · `spark_utils` | 文件系统、帧时钟、JSON 与 PNG 工具。可使用 Base，不依赖 RHI 或 Application。 |
| `engine/math` · `spark_math` | 基于 `third_party/glm` 的第一方数学门面，公开 `spark::math` 类型、函数与 `IsFinite` 等工具。仅提供头文件和 include 路径，不依赖上层模块。 |
| `engine/event` · `spark_event` | 只依赖标准库。具体事件公开继承 IEvent 并声明 final，使用 RTTI 和 std::type_index 精确分桶。 |
| `engine/input` · `spark_input` | 依赖 spark_event 和 spark_math。键鼠、触摸与窗口事件、输入状态、过滤、InputTracker 与虚拟摇杆。业务只订阅事件，禁止保存帧状态引用。 |
| `engine/application` | 窗口、平台适配（`ApplicationPlatform` / SDL3 / Headless）、文件系统注册、应用生命周期和帧循环。拥有 `EventManager` 与 `InputTracker`，公开依赖 `spark_event` 和 `spark_input`。核心 `spark_application` 不含 ImGui；可选 `spark_application_imgui` 提供统一工厂与构建期选择的 SDL3 或 Headless 适配。 |
| `spark_application_gltf_viewer` | 可选 Viewer 在 OnInit 聚合多次 glTF 导入，随后统一上传。Viewer 负责漫游、UI 和场景更新，调用 RenderSystem::Render(view)，不录制或提交命令。基础 Application 不依赖 Viewer。 |
| `engine/scene` · `spark_scene` | CPU 逻辑世界、场景独立资源、Flecs 层级、变换与实体克隆。可独立于图形设备运行。 |
| `engine/camera` · `spark_camera` | 相机位姿、投影与平台无关的输入意图和控制逻辑。仅依赖 `spark_math`，可脱离 Application 单独构建。 |
| `engine/camera` · `spark_camera_input` | 可选输入映射，依赖 spark_camera 和 spark_input。FlyCameraControllerInput 订阅 InputStateEvent 并保存相机控制意图，平台负责执行鼠标锁定请求。 |
| `engine/asset` · `spark_asset` | 读取文件并转换为 Scene 定义的 CPU 数据。解析器是私有实现。通过 Scene 接口创建实体，不创建 GPU 资源。 |
| `engine/render/render_graph` · `spark_render_graph` | 依赖 spark_rhi。Compile 仅用输出描述编译资源和执行顺序，Execute 按帧槽绑定资源、处理同步和渲染范围、向 Device 提交一次主渲染命令。Pass 借用上下文，不能自行提交。 |
| `engine/render` · `spark_render` | 从 Scene 读取逻辑数据，通过 RHI 管理 GPU 资源、准备绘制数据并由 RenderGraph 组织录制。不依赖 Asset、ImGui 或具体文件格式。`RenderSystem` 提供 `SetPostSceneGraphBuilder` 扩展回调，将外置 Pass（如 `editor::ImGuiPass`）纳入同一张 RenderGraph 统一调度。 |
| `engine/editor` · `spark_editor` | 编辑器与调试 UI 模块，独占 ImGui 生态（`ImGuiPlatform` 契约、`ImGuiLayer`、`ImGuiPass`、Widgets 与桌面 `Docked` / 移动端 `Tabbed` 布局）。`ImGuiPass` 继承 `render::IPass` 并使用官方 Vulkan backend，不认识 Application 或 SDL3。 |
| `third_party/imgui` · `spark_imgui` | 核心 Dear ImGui 源与公开头（`docking` 分支），无平台或 Vulkan 后端依赖。`spark_editor` 公开依赖它，`spark_render` 不依赖它。 |
| `samples` | 组合模块并显式链接所需输入 target。公共能力放在对应引擎模块，不另设 common 层。 |

- 引擎的 SDL3 直接依赖限于 engine/application，窗口入口统一由 SDL_main.h 适配。测试集中在根目录 tests/，通过公开接口验证行为，不直接依赖 SDL3。普通 Sample 使用 add_spark_application，Viewer 使用其封装 add_spark_gltf_viewer。editor/imgui_platform.h 定义唯一平台契约，application/imgui.h 公开工厂，具体类留在 cpp。spark_application_imgui 私有链接 spark_imgui，仅 Window 链接 SDL3，不链接 spark_editor 或 spark_render。初始触摸偏好通过 Application::PrefersTouchInput 获取。
- s00–s08 在 Windows、Linux、Android 两种模式下使用同一份 Sample C++ 和 CMake 源列表。禁止在 Sample 判断操作系统、SPARK_HEADLESS、Surface、窗口类型或 CLI 参数。透传 argc/argv 到 Application::Run，按 HasImGui()、输入状态及设备能力使用功能。资源部署由引擎 CMake 函数处理。
- 使用同名 CMake 配置和构建预设。桌面 Window 输出到 build/<platform>/<debug|release>/，三平台 Headless 输出到 build/<platform>/headless_<debug|release>/。平台目录为 windows、linux、android。Android Window 只通过 android/ 下的 Gradle 工程构建。
- SPARK_HEADLESS 在配置期决定模式。Headless 必须在没有 SDL 子模块时正常构建和运行，保留 ImGui Core 与 Vulkan backend。通过 --capture-frame 和 --output 截图，可选 --width、--height、--ui。运行目录为资源根。Android Window 构建 APK，Headless 生成独立原生可执行文件。
- 事件统一通过 EventManager 在主线程分发。内部类型放在 private，非模板逻辑放在 cpp。EventSubscription 通过 RAII 解除订阅，不能比管理器长寿。借用事件必须禁用入队。新增订阅在最外层分发结束后生效，取消立即生效。
- 原生输入在平台层转译，由 InputTracker 按序确定归属。业务事件和查询必须经过相同的 UI 过滤。每逻辑帧只重置一次瞬时输入，失焦与挂起必须取消旧操作。UI 先解除回调和过滤器，再按 GPU 完成条件释放后端。
| `third_party` / `android` | 第三方依赖与许可 / Android 工程、平台配置与资源打包。 |

- Scene 是 Render 与未来 Physics 的公共底座。Scene 不依赖 Asset、Render、Physics、RHI 或 Vulkan。Asset 和 Render 都使用 Scene 的数据契约，二者互不依赖。未来 Physics 可独立读取几何和变换，本阶段不增加物理接口。
- 共享 CPU 数据在 Scene 定义一次。Asset 可调用 Scene 的资源与实体接口。检查聚合 target 的传递依赖，避免让所有应用被动链接导入器。
- 用户直接操作 `flecs::entity`。所有自定义 ECS 组件以 Component 结尾。禁止再引入 Node 包装类、平行节点树和节点到实体的映射。
- 顶层节点通过 ChildOf 挂到 Scene 根，更深节点使用 flecs::Parent。结构修改统一走 Scene 接口，在遍历外执行。普通逻辑实体不需要空间组件。
- 每个空间实体都包含 TransformComponent 和 WorldTransformComponent。由应用在局部变换修改后显式调用 UpdateTransforms，按 Cascade 顺序更新。保持 Flecs 使用范围为实体、组件、层级与查询。
- 平台适配负责窗口系统相关操作。Application 驱动帧循环，渲染策略由上层或 Sample 决定。

### 资源类型与成员命名

- Scene 的 CPU 资源类型统一使用 `XXXData`，如 `GeometryData`、`MeshData`、`MaterialData`、`TextureData`。强类型 ID、Vertex、AABB 与 CPU 资源数据结构集中定义在 `engine/scene/resource_data.h`。
- Render 的 GPU 侧资源类型统一使用 `XXXGpu`，如 `GeometryGpu`、`MeshGpu`、`MaterialGpu`。对应所有权句柄保留完整类型名，如 `GeometryGpuHandle`。直接使用现有 RHI 句柄的纹理继续用 `rhi::ImageHandle`，无需仅为命名添加包装类。
- 系统类和存储类的成员使用 `m_` 加完整类型名的 lowerCamelCase 形式，Getter 使用 `Get` 加完整类型名。示例为 `ResourceStorage m_resourceStorage`、`GetResourceStorage()`、`SceneSystem m_sceneSystem` 和 `RenderSystem m_renderSystem`。`m_scenes` 表示场景集合，`m_renderer` 留给具体渲染器。
- `ResourceStorage` 的 `AddXXX(XXXData&&)` 校验数据和已经写入的资源引用，失败返回无效 ID。`GetXXX(XXXID) const` 返回只读借用指针，缺省或越界 ID 返回 `nullptr`。添加同类资源可能使已有指针失效。

## 5. S08 阶段约定

1. **导入。** 通过 Spark 文件系统读取选中场景的静态三角形、局部变换和五类核心 PBR 贴图。按源图片和色域去重，按规范生成缺失的切线。asset::ImportGLTF 先在临时 ImportData 中构建并校验所有数据、局部引用、父子顺序及目标容量。通过后一次性写入 Scene 并返回合成根。导入错误返回空实体，保持原场景不变，不生成错误占位资源。
2. **场景。** SceneSystem 管理多个独立 Scene 和活动指针。每个 Scene 拥有独立的 World 和一个 `ResourceStorage`，通过 `GetResourceStorage()` 访问几何、网格、材质与纹理。CreateEntity 创建空间实体，纯 ECS 对象使用 GetWorld().entity()。CloneEntity 默认递归，复制局部变换及完整的 StaticMeshComponent（MeshID 与 MaterialID）及 DirectionalLightComponent。SetParent 保留局部变换，DestroyEntity 递归销毁当前子树。
3. **资源。** 每个可达 glTF mesh 产生一份 GeometryData，共享一组 VB/IB。每个 primitive 产生一份 MeshData，记录 GeometryID、索引范围、顶点偏移及按引用顶点计算的局部 AABB。单 primitive 直接绑定到原节点，多个 primitive 各建一个单位局部变换子实体。StaticMeshComponent 配对 MeshID 和 MaterialID，材质可引用 TextureID。每个匹配实体一次索引绘制，ECS 不感知几何提交路径。上传时统一使用线性过滤和 Repeat。缺省材质使用白色因子，缺省纹理使用全局白纹理。所有资源 ID 都是当前 Scene 内的下标。
4. **绘制。** 首帧开始后、录制绘制前调用 RenderSystem::LoadScene，全量同步上传。成功后可显式调用 Scene::ReleaseCpuData 释放顶点、索引和像素，保留 ID、计数、范围与包围盒。切换时先加载目标再更新活动指针。RenderScene 绑定当前 World 的查询与 GPU 资源。单线程、单视图、不流式加载。
5. **显示。** S07 在样例侧绘制顶点色。S08 使用 Sponza 和方向光，计算 glTF Forward PBR 与自发光。相机由 `spark_camera` 的 `PerspectiveCamera` 与 `FlyCameraController` 提供，Windows 右键捕获后可飞行观察，Headless 保持固定初始视角。Set 0 动态绑定一条材质参数，Set 1 绑定五张材质图。每个 PBR 公式在 Shader 对应实现处标注可打开的来源链接。
6. **文件。** 先搜索 Sample 私有目录，再搜索打包的 assets/。只通过 add_spark_assets 声明所需相对路径，根 assets/ 由用户管理，不纳入 Git。

## 6. 所有权与生命周期

- `Context` 管理其拥有的 Vulkan 实例和逻辑设备。`Device` 借用 Context，资源和同步对象借用 Device。WSI 等上层所有者可以持有 `ContextHandle` 和 `DeviceHandle`，并保证先清理设备侧资源，再释放 Device，最后释放 Context。子对象不得用强引用延长父级寿命。
- 按值存储简单数据，独占所有权可用对象成员或 `std::unique_ptr`。引擎共享所有权统一使用 `engine/base/intrusive.h` 中的 `IntrusivePtr<T>` 或对应的 Handle，临时或父级借用用指针或引用。禁止循环强引用。未经确认不得修改引用获取、转移、释放或线程安全语义。
- 先 UnloadScene 再销毁被借用的 Scene。Device 须覆盖 RenderSystem 生命周期。禁止跨 Scene 使用 ID、在容器扩容后保留资源引用或在加载期间改动资源表。
- World 销毁后禁止使用任何旧实体或查询。不得跨结构修改保存组件地址。删除根或跨 World 重挂必须被 Scene 拒绝。
- 明确每个原生句柄的销毁权。交换链提供的 `VkImage` 由交换链管理。外部传入的句柄须明确是否接管。清理按依赖逆序执行，覆盖部分初始化失败；回收使用的父对象、函数表及分配器必须仍然有效。
- CPU 封装析构和原生对象销毁分别判断。强引用归零触发 CPU 封装析构。原生对象须等所有相关 GPU 使用结束后销毁或复用。可由 Device 在帧槽完成后延迟回收；尚未实现延迟回收时，由调用方保证完成条件。未经确认，不为每次 Draw、Dispatch 或资源绑定增加自动强引用。

## 7. Vulkan 同步和资源状态

- 普通 RHI 资源访问由调用方声明执行依赖、内存依赖和图像布局转换。根据实际场景使用 stage、access、layout、subresource range 和 queue family ownership transfer。同队列提交顺序不能代替必要的资源依赖。
- 明确允许在契约内封装同步，例如 WSI 在首次访问 backbuffer 的提交中加入 acquire 等待。资源初始化上传、瞬态附件和 Render Graph 的同步由各自的接口契约定义，按已确认的迁移阶段引入。
- 区分暂存提交、flush 到 Vulkan 和 CPU 等待 GPU。帧槽复用以其所有相关队列的完成标记为准，基础路径可以用 fence。禁止重置、释放或重录 pending 的 command buffer，禁止重置或销毁仍含 pending buffer 的 command pool。
- CommandPool 必须与目标队列族兼容。按 Vulkan 要求同步命令池和队列的主机访问。多个角色共用同一个 `VkQueue` 时，要协同这些角色对该句柄的访问。
- Acquire semaphore 按实际执行其等待的提交跟踪回收。Present wait semaphore 由 WSI 按呈现侧完成条件跟踪，可按交换链图像管理，或在支持且启用时用 present fence。普通渲染 fence 不足以证明 present 已消费该 semaphore。
- 常规帧循环保留并行度，避免无条件使用 `vkDeviceWaitIdle()` 和 `vkQueueWaitIdle()`。重建、退出和错误清理中的等待要覆盖实际需要回收的工作和对象。

## 8. 兼容性、代码与验证

- 基础路径保持 Vulkan 1.1 兼容。Timeline Semaphore、Synchronization2、Dynamic Rendering 等按需启用，先查询能力并说明不可用时的行为。三个操作系统的窗口和输入统一走 SDL3。涉及 Android 渲染时，按实际设备能力考虑附件 load/store、瞬态内存及 Render Pass/Subpass。
- 遵循 C++20、现有命名和格式、CMake targets、presets 与 Android 构建入口。优先复用已有依赖。引入新依赖、升级第三方或提高最低版本前，须经用户确认。
- 检查 Vulkan 创建、分配、提交、等待和其他关键操作的返回值，使用项目已有的日志和错误处理。用 RAII 管理拥有的句柄，明确移动时如何转移销毁权。
- 按变更范围运行现有测试或最小 Sample，环境允许时执行适用的 Windows、Linux 或 Android 构建。Vulkan 运行验证优先使用 Validation Layer，重点检查创建、失败清理、提交、回收与相关的交换链行为。
- S08 分层验收。先在无 Device 条件下测试导入、材质映射、克隆、变换与失败前后的场景一致性。再验证资源复用、提交次数、绘制计数和失败清理。最后检查 S07 原基准、S08 Headless 图像（相机改动前后同环境对比）和 Android 资源打包。禁止用更新既有基准掩盖回归。
- 使用 `tests/fixtures/asset/models/pair.gltf` 验证共享行为时显式选择场景 0。导入一次、递归克隆一次，预期一份 CPU 几何、一组 GPU VB/IB、两个 Mesh、两个材质、同一源图片的两份色域记录、八个可绘制实体和八次索引绘制。文件默认场景为 1，单实例只产生两次绘制。
- 只修改用户确认的范围，保留无关的用户改动。交付时说明改动、实际完成的验证和仍未验证的内容。变更本文的核心约束须由用户确认。
