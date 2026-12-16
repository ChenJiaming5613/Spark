# Spark — AGENTS.md

本文件适用于 Spark 仓库。工作前阅读目标模块、调用方、测试及适用的目录级 `AGENTS.md`。先检查工作树，保留用户已有改动。

## 1. 项目范围

- Spark 是轻量实时渲染框架，只使用 Vulkan，只支持 Windows 和 Android。最低图形 API 目标为 Vulkan 1.1。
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
| `engine/utils` · `spark_utils` | 文件系统、事件、帧时钟、JSON 与 PNG 工具。可使用 Base，不依赖 RHI 或 Application。 |
| `engine/rhi` · `spark_rhi` | Vulkan Context、Device、队列、命令录制、同步、资源和 WSI。不依赖上层场景、渲染策略或应用。 |
| `engine/application` | 窗口、事件、文件系统注册、应用生命周期和帧循环。 |
| `engine/scene` · `spark_scene` | CPU 逻辑世界、共享几何、Flecs 层级、变换与 Prefab 实例化。可独立于图形设备运行。 |
| `engine/asset` · `spark_asset` | 读取文件并转换为 Scene 定义的 CPU 数据。解析器是私有实现。不得创建运行时实体或 GPU 资源。 |
| `engine/render` · `spark_render` | 从 Scene 读取逻辑数据，通过 RHI 管理 GPU 资源、准备绘制数据并录制命令。不依赖 Asset 或具体文件格式。 |
| `samples` | 组合模块，展示正常调用路径，验证阶段目标。 |
| `third_party` / `android` | 第三方依赖与许可 / Android 工程、平台配置与资源打包。 |

- Scene 是 Render 与未来 Physics 的公共底座。Scene 不依赖 Asset、Render、Physics、RHI 或 Vulkan。Asset 和 Render 都使用 Scene 的数据契约，二者互不依赖。未来 Physics 可独立读取几何和变换，本阶段不增加物理接口。
- 共享 CPU 数据在 Scene 定义一次。Asset 可以只依赖 Scene 的纯数据头。检查聚合 target 的传递依赖，避免让所有应用被动链接导入器。
- 用户直接操作 `flecs::entity`。所有自定义 ECS 组件以 Component 结尾。禁止再引入 Node 包装类、平行节点树和节点到实体的映射。
- 顶层节点通过 ChildOf 挂到 Scene 根，更深节点使用 flecs::Parent。结构修改统一走 Scene 接口，在遍历外执行。普通逻辑实体不需要空间组件。
- 每个空间实体都包含 TransformComponent 和 WorldTransformComponent。由应用在局部变换修改后显式调用 UpdateTransforms，按 Cascade 顺序更新。保持 Flecs 使用范围为实体、组件、层级与查询。
- 平台适配负责窗口系统相关操作。Application 驱动帧循环，渲染策略由上层或 Sample 决定。

## 5. S08 阶段约定

本节描述静态 glTF 导入与世界空间法线可视化的迁移目标。以下名称用于定位设计职责。实际实现状态以当前工作树为准，具体签名和验收以用户指定的设计稿为准。仅在处理该阶段任务时应用本节。

1. **导入。** `asset::ImportGLTF` 通过 Spark 文件系统读取 glTF 或 GLB，输出自包含的 `scene::PrefabData`。保留所选场景的多根层级、局部变换和共享 Mesh。缺失法线时生成面法线。导入失败保留原输出。
2. **注册。** `SceneSystem` 管理多个独立 World 和共享的 MeshStorage。RegisterPrefab 将 CPU 几何移入只追加的资源表，生成可重复实例化的 Prefab。区分文件局部索引与资源域内 MeshID。
3. **实例化。** `Scene::Instantiate` 返回统一根 Entity，每个源节点创建一个空间实体。带几何的实体使用 `scene::MeshComponent` 保存 MeshID。销毁按当前层级递归处理，先前移出的子树继续存在。
4. **准备与绘制。** `RenderSystem::PrepareResources` 按 MeshID 增量准备 GPU Mesh，共享几何只上传一次。批量提交，避免逐 Mesh 等待。RenderPass 内只消费已准备资源。缺失资源或资源域不匹配时明确失败。
5. **显示。** 保留 S07 的顶点颜色路径。S08 用同一个模型创建两个实例，法线按世界矩阵线性部分的逆转置变换，处理非均匀缩放、镜像与退化情况。片元阶段重新归一化，线性颜色为 `0.5 * N + 0.5`。
6. **范围。** 当前采用单线程场景更新、单视图和静态三角网格。暂缓材质、纹理、蒙皮、动画、多场景调度、动态卸载和 GPU Driven 实现。后续阶段由用户另行指定。

## 6. 所有权与生命周期

- `Context` 管理其拥有的 Vulkan 实例和逻辑设备。`Device` 借用 Context，资源和同步对象借用 Device。WSI 等上层所有者可以持有 `ContextHandle` 和 `DeviceHandle`，并保证先清理设备侧资源，再释放 Device，最后释放 Context。子对象不得用强引用延长父级寿命。
- 按值存储简单数据，独占所有权可用对象成员或 `std::unique_ptr`。引擎共享所有权统一使用 `engine/base/intrusive.h` 中的 `IntrusivePtr<T>` 或对应的 Handle，临时或父级借用用指针或引用。禁止循环强引用。未经确认不得修改引用获取、转移、释放或线程安全语义。
- Scene 和 RenderSystem 借用同一 MeshStorage。SceneSystem 的生命周期覆盖这些借用。Prefab 由调用方按值持有，实例化后可释放。禁止跨资源域使用 ID，禁止跨存储扩容保留几何引用。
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

- 基础路径保持 Vulkan 1.1 兼容。Timeline Semaphore、Synchronization2、Dynamic Rendering 等按需启用，先查询能力并说明不可用时的行为。Windows 和 Android 的平台调用放在对应适配层。涉及 Android 渲染时，按实际设备能力考虑附件 load/store、瞬态内存及 Render Pass/Subpass。
- 遵循 C++20、现有命名和格式、CMake targets、presets 与 Android 构建入口。优先复用已有依赖。引入新依赖、升级第三方或提高最低版本前，须经用户确认。
- 检查 Vulkan 创建、分配、提交、等待和其他关键操作的返回值，使用项目已有的日志和错误处理。用 RAII 管理拥有的句柄，明确移动时如何转移销毁权。
- 按变更范围运行现有测试或最小 Sample，环境允许时执行适用的 Windows 或 Android 构建。Vulkan 运行验证优先使用 Validation Layer，重点检查创建、失败清理、提交、回收与相关的交换链行为。
- S08 分层验收。先在无 Device 条件下测试导入、注册、实例化、变换与回滚。再验证资源复用、提交次数、绘制计数和失败清理。最后检查 S07 原基准、S08 Headless 法线图和 Android 资源打包。禁止用更新既有基准掩盖回归。
- 使用 `tests/fixtures/asset/models/pair.gltf` 验证共享行为时显式选择场景 0。注册一次、实例化两次，预期一份 CPU 几何、一份 GPU Mesh、四个可绘制实体和八次索引绘制。文件默认场景为 1，单实例只产生两次绘制。
- 只修改用户确认的范围，保留无关的用户改动。交付时说明改动、实际完成的验证和仍未验证的内容。变更本文的核心约束须由用户确认。
