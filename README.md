# Spark

Spark 是面向 Windows 和 Android 的 Vulkan 1.1 实时渲染框架。

## Scene 样例

`spark_s07_scene` 用 Flecs 父子关系和 Cascade 查询驱动三个立方体。三个立方体共享同一个 MeshID 和一组 GeometryGpu 顶点及索引缓冲。父节点带动左右立方体绕转，中间立方体同时绕自身 X 轴旋转。Scene 使用 Flecs `v4.2.0`（`6566d4b7bdc597d0b74d5e0a4104d4ae6ac49402`，MIT）。

`spark_s08_gltf_scene` 通过方向光和 glTF Metallic-Roughness Forward PBR 显示 Sponza。初次使用时，在项目根目录准备 [glTF-Sample-Assets](https://github.com/KhronosGroup/glTF-Sample-Assets)。已有本地副本时跳过此步。

```powershell
git clone https://github.com/KhronosGroup/glTF-Sample-Assets.git assets/glTF-Sample-Assets
```

根目录 `assets/` 由用户维护，Git 忽略。S08 只打包 `glTF-Sample-Assets/Models/Sponza` 子树。通过 `add_spark_assets(target relative_path ...)` 声明所需目录或文件。运行时传入相对路径，先查 Sample 私有目录，再查其下的 `assets/`。Windows 使用可执行文件目录，Android 使用 APK assets 根。外部图片和 .bin 相对于模型解析。没有模型时仍可单独构建其他目标和测试。

S08 基准图由 Spark 对 [DamagedHelmet](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/6927e3f720516e33929f0361d564a2c075f4b3d2/Models/DamagedHelmet) 进行无光照渲染生成。模型重建和转换 © 2018 ctxwing，遵循 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。早期模型 © 2016 theblueturtle_，遵循 [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/)。模型文件不随 Spark 分发。该基准对应早期 DamagedHelmet 版本；当前样例使用 Sponza，验收相机改动时应在同一环境抓取改动前后截图对比，不要直接覆盖既有基准。

### S08 相机操作

S08 持有一台透视飞行相机。窗口有焦点且按住鼠标右键时隐藏光标进入飞越；松开右键、窗口失焦或关闭窗口会结束捕获，重新聚焦后须再次按下右键。W/S 沿视线前后（含俯仰后的垂直分量），A/D 沿相机左右，Q/E 始终沿世界上下，按住 Shift 临时加速，滚轮按档调整基础移动速度。未按右键时鼠标和键盘不改变相机。Headless 运行沿用固定初始视角，不接入键鼠输入。

在 Windows C++ 开发终端构建并运行样例。

```powershell
git submodule update --init --recursive
cmake --preset ninja-debug -DBUILD_TESTING=ON
cmake --build build/debug --target spark_s07_scene spark_s08_gltf_scene spark_scene_tests spark_camera_tests
ctest --test-dir build/debug -R "^spark_(camera|scene)_tests$" --output-on-failure
.\build\debug\samples\s07_scene\spark_s07_scene.exe
```

若只运行 CPU 测试，可使用独立构建目录并关闭 Application。

```powershell
cmake --preset ninja-debug -B build/scene-cpu -DSPARK_BUILD_APPLICATION=OFF -DBUILD_TESTING=ON
cmake --build build/scene-cpu --target spark_scene_tests spark_camera_tests
ctest --test-dir build/scene-cpu -R "^spark_(camera|scene)_tests$" --output-on-failure
```

从构建根目录运行 Headless 回归。脚本在每个样例的工作目录写入 `spark.run.json`。

```powershell
cmake --build build/debug
python tests/regression/run_regression.py --exe-dir build/debug/samples --configuration . --work-dir build/debug/regression --baseline tests/regression/baselines.json
```

在已配置 SDK、NDK 和 JDK 的主机，从 `android` 构建样例 APK。

```powershell
.\gradlew.bat :app:assembleSpark_s07_sceneDebug :app:assembleSpark_s08_gltf_sceneDebug
```

## Scene 与 Render 的调用约定

1. `SceneSystem::CreateScene()` 返回独立的 Scene，第一个自动激活。每个 Scene 拥有独立的 Flecs World 和 `ResourceStorage`。通过 `scene.GetResourceStorage()` 访问四类资源。手动构建时先 AddGeometry 再 AddMesh，先 AddTexture 再 AddMaterial。用 `StaticMeshComponent{meshID, materialID}` 配对网格与材质。ID 只在本场景内有效，查询无效 ID 返回 `nullptr`。
2. `asset::ImportGLTF(scene, path)` 可多次调用。先构建临时数据并完成校验，再写入 Scene。每个源 mesh 共享一组 VB/IB，每个 primitive 对应一个独立 Mesh。单 primitive 直接挂在原节点，多 primitive 各自挂在新增的子实体上。成功返回合成根，引用的图片损坏、缺失等导入错误返回空实体，保留原场景。合法省略的可选属性仍使用默认语义。支持外部、data URI 和 GLB 内嵌 PNG/JPEG，读取五类核心贴图和 TEXCOORD_0，按色域创建 GPU 纹理，统一 Linear + Repeat、单级纹理和不透明输出。有 UV0 时，缺失或退化的切线由 MikkTSpace 生成。
3. `CreateEntity(parent)` 创建空间实体，`CloneEntity(entity, recursive = true)` 在根下复制局部变换和网格、材质引用。`SetParent` 保留局部变换，`DestroyEntity` 递归删除当前子树。纯 ECS 对象用 `GetWorld().entity()`。层级结构变动在遍历外完成。每帧修改变换后执行 `UpdateTransforms()`。
4. 在主线程调用 `RenderSystem::Init(device)`。首帧开始后、录制绘制前调用 `LoadScene(scene)`。同步上传全部几何、纹理和材质。加载期间保持资源表不变。成功后可显式 `scene.ReleaseCpuData()` 释放几何数组与像素。若之后卸载，此场景需从源数据重建。频繁切换的场景可保留 CPU 数据。
5. 调用方打开 ColorDepth Pass，调用 `Render(cmd, pass, view)` 一次，再结束 Pass 并提交。S08 从场景收集 DirectionalLightComponent，使用动态 SSBO 绑定当前材质，执行前向 BRDF、发光和 Khronos PBR Neutral 色调映射。S07 在样例侧使用顶点色管线。没有加载场景时不产生场景绘制。
6. 切换前提交上一帧所有命令，在新的可用帧开始时调用 LoadScene。成功后再 SetActiveScene。预检失败保留旧场景，旧资源卸载后加载失败则 GetLoadedScene 返回空，应用应同步清空活动指针。上传提交或等待失败须退出帧循环。销毁 Scene 前 UnloadScene 或先销毁已完成 GPU 工作的 RenderSystem，Device 最后销毁。
