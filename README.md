# Spark

Spark 是面向 Windows、Linux 和 Android 的 Vulkan 1.1 实时渲染框架。

输入消费和新样例接入见 [输入订阅与 glTF Viewer](docs/Event-Input-GltfViewer.md)。基础样例继续使用 Application。场景浏览样例可派生 GltfViewerApplication，在 OnInit 中加载一个或多个模型，按需覆盖 OnUI、OnUpdate 和 OnRender。

S08 的渲染流程、Pass 接口与测试见 [RenderGraph v1](docs/RenderGraph.md)。

## Scene 样例

`spark_s07_scene` 用 Flecs 父子关系和 Cascade 查询驱动三个立方体。三个立方体共享同一个 MeshID 和一组 GeometryGpu 顶点及索引缓冲。父节点带动左右立方体绕转，中间立方体同时绕自身 X 轴旋转。Scene 使用 Flecs `v4.2.0`（`6566d4b7bdc597d0b74d5e0a4104d4ae6ac49402`，MIT）。

`spark_s08_gltf_scene` 通过方向光和 glTF Metallic-Roughness Forward PBR 显示 Sponza。初次使用时，在项目根目录准备 [glTF-Sample-Assets](https://github.com/KhronosGroup/glTF-Sample-Assets)。已有本地副本时跳过此步。

```powershell
git clone https://github.com/KhronosGroup/glTF-Sample-Assets.git assets/glTF-Sample-Assets
```

根目录 `assets/` 由用户维护，Git 忽略。S08 只打包 `glTF-Sample-Assets/Models/Sponza` 子树。通过 `add_spark_assets(target relative_path ...)` 声明所需目录或文件。运行时传入相对路径，先查 Sample 私有目录，再查其下的 `assets/`。Window 使用 SDL 应用目录（Android 为 APK assets 根），Headless 使用进程启动时的工作目录，截图相对路径也从该目录解析。外部图片和 .bin 相对于模型解析。没有模型时仍可单独构建其他目标和测试。

S08 基准图由 Spark 对 [DamagedHelmet](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/6927e3f720516e33929f0361d564a2c075f4b3d2/Models/DamagedHelmet) 进行无光照渲染生成。模型重建和转换 © 2018 ctxwing，遵循 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。早期模型 © 2016 theblueturtle_，遵循 [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/)。模型文件不随 Spark 分发。该基准对应早期 DamagedHelmet 版本；当前样例使用 Sponza，验收相机改动时应在同一环境抓取改动前后截图对比，不要直接覆盖既有基准。

### S08 相机操作

S08 持有一台透视飞行相机。窗口有焦点且按住鼠标右键时隐藏光标进入飞越；松开右键、窗口失焦或关闭窗口会结束捕获，重新聚焦后须再次按下右键。W/S 沿视线前后（含俯仰后的垂直分量），A/D 沿相机左右，Q/E 始终沿世界上下，按住 Shift 临时加速，滚轮按档调整基础移动速度。未按右键时鼠标和键盘不改变相机。Headless 运行沿用固定初始视角，不接入键鼠输入。

## 构建目录与预设

从仓库根执行 `cmake --list-presets` 查看可用配置。配置和构建使用同名 Ninja 预设。桌面预设按宿主系统显示。设置 `ANDROID_NDK_HOME` 指向 NDK 根目录后可使用 Android Headless 预设。Android 窗口应用由 `android/` 下的 Gradle 工程管理，保留其构建目录和 flavor。

| Debug 预设 | 输出目录 | Release 预设 |
|---|---|---|
| `windows-debug` | `build/windows/debug/` | `windows-release` |
| `windows-headless-debug` | `build/windows/headless_debug/` | `windows-headless-release` |
| `linux-debug` | `build/linux/debug/` | `linux-release` |
| `linux-headless-debug` | `build/linux/headless_debug/` | `linux-headless-release` |
| `android-headless-debug` | `build/android/headless_debug/` | `android-headless-release` |

Release 目录使用 `release/` 和 `headless_release/`。每个预设在对应目录生成 compile_commands.json。仓库 .clangd 默认指向 Windows Debug；使用其他配置时可用 clangd 的 `--compile-commands-dir` 指向相应构建目录。切换平台或模式请重新配置，不要移动旧 CMake 缓存。

在 Windows C++ 开发终端构建并运行样例。

```powershell
git submodule update --init --recursive
cmake --preset windows-debug -DBUILD_TESTING=ON
cmake --build --preset windows-debug --target spark_s07_scene spark_s08_gltf_scene spark_scene_tests spark_camera_tests
ctest --test-dir build/windows/debug -R "^spark_(camera|scene)_tests$" --output-on-failure
.\build\windows\debug\samples\s07_scene\spark_s07_scene.exe
```

若只运行 CPU 测试，可使用独立构建目录并关闭 Application。

```powershell
cmake --preset windows-debug -B build/windows/scene_cpu -DSPARK_BUILD_APPLICATION=OFF -DBUILD_TESTING=ON
cmake --build build/windows/scene_cpu --target spark_scene_tests spark_camera_tests
ctest --test-dir build/windows/scene_cpu -R "^spark_(camera|scene)_tests$" --output-on-failure
```

## Window 与 Headless

使用 CMake 3.30 及以上版本、C++20 和宿主机上的 slangc。默认从 PATH 或 VULKAN_SDK 查找 slangc，也可配置 `-DSPARK_USE_LOCAL_SLANGC=OFF` 由 ShaderMake 获取。两种模式使用不同的构建目录，`SPARK_BUILD_APPLICATION=OFF` 仍可单独构建核心库与 CPU 测试。

| 平台 | Window，SPARK_HEADLESS=OFF | Headless，SPARK_HEADLESS=ON |
|---|---|---|
| Windows | 桌面 EXE，部署 SDL3 DLL | 命令行 EXE |
| Linux | SDL3 桌面窗口，需要对应桌面后端的开发包 | ELF，无需显示服务器 |
| Android | Gradle 构建 APK，SDL Activity 加载共享库 | NDK 原生 ELF，通过 adb shell 运行 |

平台和模式由引擎选择。Sample 使用 `SPARK_APPLICATION_MAIN(SparkMain)`，将参数透传给 `app.Run(argc, argv)`，使用 Backbuffer API 录制相同的命令。带 UI 的 Sample 包含 `application/imgui.h`，调用 CreateImGuiPlatform，按 HasImGui() 绘制面板。应用层与 Render 共用同一套可选 UI 接口。

### 桌面离屏截图

下例使用 Linux，Windows 使用对应的 windows-headless-release 预设和 build/windows/headless_release 目录。从仓库根执行。仅构建 Headless 时可跳过 SDL 子模块，仍需 Dear ImGui 与其 Vulkan backend。Window 则需要完整子模块。

```sh
git submodule update --init --recursive -- 'third_party/*' ':(exclude)third_party/SDL'
cmake --preset linux-headless-release
cmake --build --preset linux-headless-release --target spark_s00_clear
cd build/linux/headless_release/samples/s00_clear
./spark_s00_clear --capture-frame 2 --width 240 --height 180 --output out/clear.png
```

Windows 运行对应的 .exe。截图帧号从 1 开始，首帧时间为 0，以后每帧增加 1/60 秒。必须提供正数 `--capture-frame` 和非空 `--output`，宽高可单独覆盖。文件按 PNG 编码，按需创建父目录，出错时返回非零。使用 `--help` 查看参数。程序不读取旧运行配置，命令行无法改变构建模式。

默认不创建 ImGui Context。需要截图包含面板时，在已部署资源的 s08 运行目录执行以下命令。没有接入 UI 的 Sample 不会因为传参自动出现面板。

```sh
./spark_s08_gltf_scene --capture-frame 3 --output scene.png
./spark_s08_gltf_scene --capture-frame 3 --output scene-ui.png --ui
```

### 桌面回归

准备好 Sponza 后，从仓库根执行。脚本自动识别单配置和多配置目录；多配置生成器使用 `--configuration Release` 等指定实际配置。s08 的历史基准对应旧模型，需单独核对同环境下的 Sponza 截图。

```sh
cmake --build --preset linux-headless-release
ctest --test-dir build/linux/headless_release --output-on-failure
python tests/regression/run_regression.py --exe-dir build/linux/headless_release/samples --work-dir build/linux/headless_release/regression --baseline tests/regression/baselines.json
```

### Android Headless

以下命令使用 POSIX Shell、NDK、Ninja 和一台已授权的 arm64 设备。API 31 与当前 APK 最低版本一致。设备仍需可用的 Vulkan 1.1 驱动。只构建 s00 可省去模型资产。

```sh
cmake --preset android-headless-debug
cmake --build --preset android-headless-debug --target spark_s00_clear
adb shell 'mkdir -p /data/local/tmp/spark/s00'
adb push build/android/headless_debug/samples/s00_clear/spark_s00_clear /data/local/tmp/spark/s00/
adb shell 'cd /data/local/tmp/spark/s00 && chmod 755 spark_s00_clear && ./spark_s00_clear --capture-frame 2 --output clear.png'
adb pull /data/local/tmp/spark/s00/clear.png ./android-clear.png
```

运行其他样例时，同时推送输出目录下的 shaders、assets 和需要的私有文件（如 s06 的 texture.jpg），保持相对路径。通过 adb shell 切换到该目录再启动程序，无需安装 APK。

### Android Window

在已配置 SDK、NDK 和 JDK 的主机，从 `android` 构建样例 APK。

```powershell
.\gradlew.bat :app:assembleSpark_s07_sceneDebug :app:assembleSpark_s08_gltf_sceneDebug
```

## Scene 与 Render 的调用约定

1. `SceneSystem::CreateScene()` 返回独立的 Scene，第一个自动激活。每个 Scene 拥有独立的 Flecs World 和 `ResourceStorage`。通过 `scene.GetResourceStorage()` 访问四类资源。手动构建时先 AddGeometry 再 AddMesh，先 AddTexture 再 AddMaterial。用 `StaticMeshComponent{meshID, materialID}` 配对网格与材质。ID 只在本场景内有效，查询无效 ID 返回 `nullptr`。
2. `asset::ImportGLTF(scene, path)` 可多次调用。先构建临时数据并完成校验，再写入 Scene。每个源 mesh 共享一组 VB/IB，每个 primitive 对应一个独立 Mesh。单 primitive 直接挂在原节点，多 primitive 各自挂在新增的子实体上。成功返回合成根，引用的图片损坏、缺失等导入错误返回空实体，保留原场景。合法省略的可选属性仍使用默认语义。支持外部、data URI 和 GLB 内嵌 PNG/JPEG，读取五类核心贴图和 TEXCOORD_0，按色域创建 GPU 纹理，统一 Linear + Repeat、单级纹理和不透明输出。有 UV0 时，缺失或退化的切线由 MikkTSpace 生成。
3. `CreateEntity(parent)` 创建空间实体，`CloneEntity(entity, recursive = true)` 在根下复制局部变换和网格、材质引用。`SetParent` 保留局部变换，`DestroyEntity` 递归删除当前子树。纯 ECS 对象用 `GetWorld().entity()`。层级结构变动在遍历外完成。每帧修改变换后执行 `UpdateTransforms()`。
4. 在主线程调用 `RenderSystem::Init(device)`。首帧开始后、录制绘制前调用 `LoadScene(scene)`。同步上传全部几何、纹理和材质。加载期间保持资源表不变。成功后可显式 `scene.ReleaseCpuData()` 释放几何数组与像素。若之后卸载，此场景需从源数据重建。频繁切换的场景可保留 CPU 数据。
5. 在有效帧内调用 `RenderSystem::BeginFrame()`，准备 UI 后调用一次 `RenderSystem::Render(view)`。RenderGraph 负责图内资源、同步、录制和提交。Viewer 可覆盖 `OnRender(const render::RenderView& view)` 并调用 `RenderScene(view)`。S08 从场景收集 DirectionalLightComponent，使用动态 SSBO 绑定当前材质，执行前向 BRDF、发光和 Khronos PBR Neutral 色调映射。S07 在样例侧使用顶点色管线。没有加载场景时不产生场景绘制。
6. 切换前提交上一帧所有命令，在新的可用帧开始时调用 LoadScene。成功后再 SetActiveScene。预检失败保留旧场景，旧资源卸载后加载失败则 GetLoadedScene 返回空，应用应同步清空活动指针。上传提交或等待失败须退出帧循环。销毁 Scene 前 UnloadScene 或先销毁已完成 GPU 工作的 RenderSystem，Device 最后销毁。
