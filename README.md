# Spark

Spark 是面向 Windows 和 Android 的 Vulkan 1.1 实时渲染框架。

## Scene 样例

`spark_s07_scene` 用 Flecs 父子关系和 Cascade 查询驱动三个立方体。三个立方体共享一个 GPU Mesh。父节点带动左右立方体绕转，中间立方体同时绕自身 X 轴旋转。Scene 使用 Flecs `v4.2.0`（`6566d4b7bdc597d0b74d5e0a4104d4ae6ac49402`，MIT）。

`spark_s08_gltf_scene` 从 `models/wedge.glb` 导入静态几何，在同一个场景中创建两个实例并显示世界空间法线。可用样例目录中的 `models/generate.py` 重新生成自制模型。

在 Windows C++ 开发终端构建并运行样例。

```powershell
git submodule update --init --recursive
cmake --preset ninja-debug -DBUILD_TESTING=ON
cmake --build build/debug --target spark_s07_scene spark_s08_gltf_scene spark_scene_tests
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
.\gradlew.bat :app:assembleSpark_s07_sceneDebug :app:assembleSpark_s08_gltf_sceneDebug
```

## Scene 与 Render 的调用约定

- Scene 使用单线程。用户直接读写 `flecs::entity` 上的组件。通过 Scene 的 CreateNode、SetParent 和 DestroyNode 修改层级。重挂保留局部变换，销毁按当前子树级联。World 销毁后不可再使用旧实体或查询。
- `asset::ImportGLTF` 输出 PrefabData。`SceneSystem::RegisterPrefab` 注册共享几何，`Scene::Instantiate` 返回实例根。模板释放不影响已创建的场景。不同场景共享几何时必须属于同一 SceneSystem。
- 首帧开始后、录制 backbuffer 命令前调用 `RenderSystem::PrepareResources`。新增几何后再次调用。上传提交或等待失败应退出帧循环。RenderSystem 的生命周期须覆盖 GPU 使用，Device 和 MeshStorage 须覆盖 RenderSystem 的借用。
- 每帧修改 TransformComponent 后调用 `Scene::UpdateTransforms()`。调用方开启 ColorDepth Pass 后录制一次单视图 `RenderSystem::Render`，然后结束 Pass 并提交成功的命令缓冲。
