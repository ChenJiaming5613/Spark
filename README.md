# Spark

Spark 是面向 Windows 和 Android 的 Vulkan 1.1 实时渲染框架。

## Scene 样例

`spark_s07_scene` 用一棵独立节点树和三条 Flecs Entity 驱动三个立方体。三个立方体共享一个 GPU Mesh。父节点带动左右立方体绕转，中间立方体同时绕自身 X 轴旋转。Scene 使用 Flecs `v4.2.0`（`6566d4b7bdc597d0b74d5e0a4104d4ae6ac49402`，MIT）。

在 Windows C++ 开发终端构建并运行样例。

```powershell
git submodule update --init --recursive
cmake --preset ninja-debug -DBUILD_TESTING=ON
cmake --build build/debug --target spark_s07_scene spark_scene_tests
ctest --test-dir build/debug -R "^spark_scene_tests$" --output-on-failure
.\build\debug\samples\s07_scene\spark_s07_scene.exe
```

若只运行 CPU 测试，可使用独立构建目录并关闭 Application。

```powershell
cmake --preset ninja-debug -B build/scene-cpu -DSPARK_BUILD_APPLICATION=OFF -DBUILD_TESTING=ON
cmake --build build/scene-cpu --target spark_scene_tests
ctest --test-dir build/scene-cpu -R "^spark_scene_tests$" --output-on-failure
```

从构建根目录运行 Headless 回归。脚本在每个样例的工作目录写入 `spark.run.json`。

```powershell
cmake --build build/debug
python tests/regression/run_regression.py --exe-dir build/debug/samples --configuration . --work-dir build/debug/regression --baseline tests/regression/baselines.json
```

在已配置 SDK、NDK 和 JDK 的主机，从 `android` 构建样例 APK。

```powershell
.\gradlew.bat :app:assembleSpark_s07_sceneDebug
```

## Scene 与 Render 的调用约定

- Scene 使用单线程。外部 `NodeHandle`、Flecs Entity 和 Query 必须先于 Scene 释放。变换槽的索引在节点存活期间保持稳定，存储扩容会使借用的局部和世界矩阵引用失效。增删子节点会使借用的子列表失效。
- 在首帧开始后、录制 backbuffer 命令前创建 Mesh。`CreateMesh` 等待上传 fence，上传提交或等待失败时退出帧循环。调用方在所有相关 GPU 工作结束后释放 Renderer 和 Mesh，并保证 Device 贯穿资源的销毁过程。
- 每帧先更新局部 TRS，再调用 `Scene::UpdateTransforms()`。调用方开启 ColorDepth Pass 后录制一次单视图 `Renderer::Render`，然后结束 Pass 并提交成功的命令缓冲。
