# Spark RenderGraph v1

`spark_render_graph` 只直接链接 `spark_rhi`。入口为 [render_graph.h](../engine/render/render_graph/render_graph.h)，使用示例见 [RenderSystem](../engine/render/render_system.cpp) 和 [离屏集成测试](../tests/render_graph_vulkan_test.cpp)。

声明阶段使用 `RenderGraphPass` 和 `RenderGraphTexture`。编译后，图内部用 `CompiledRenderGraphPass` 和 `CompiledRenderGraphTexture` 保存执行计划。S08 开启 UI 时，ForwardLit 与 ImGui 两个节点在同一个渲染范围内依次绘制。

## 声明与执行

```cpp
using namespace spark::render;

class ClearPass final : public IPass
{
public:
    void Setup(RenderGraphPass& node) override
    {
        node.AddColorOutput("SceneColor", {});
        node.SetClearColor(0, {.float32 = {0.04f, 0.04f, 0.04f, 1.f}});
    }

    // 清屏由图在开始渲染范围时执行，无需额外绘制。
    bool Execute(RenderGraphContext&) override { return true; }
};

void Build(RenderGraph& graph, ClearPass& clear, IPass* ui)
{
    graph.AddPass("Clear", clear);
    if(ui)
        graph.AddPass("ImGui", *ui);
    graph.SetBackbufferSource(ui ? "FinalColor" : "SceneColor");
}
```

- [IPass](../engine/render/render_graph/pass.h) 定义绘制行为。图借用实例，调用者须保证其地址稳定，直到图 Reset 或销毁。每次成功注册立即调用一次 `Setup`，传入逻辑节点 `RenderGraphPass`。Setup 期间禁止嵌套注册、重置或编译。
- 示例中的 UI 在 `Setup` 中调用 `node.AddColorOutput("FinalColor", {}, "SceneColor")`。S08 使用 ForwardLitPass 生成 SceneColor 和深度附件。合并后仍按依赖顺序分别调用两个实现的 `Execute`，被裁剪的节点不会执行。
- `Compile({extent, format})` 在 CPU 上验证全部声明，从最终颜色反向遍历，只为可达节点生成执行计划。重复编译相同参数复用计划。尺寸与格式变化时在 GPU 安全点重新编译，拓扑变化时先 Reset 再声明。每个名称只能有一个 writer。
- 尺寸通过 `RenderGraphTextureDesc::sizeMode` 指定。默认 `TextureSizeMode::BackbufferRelative`，0.5 代表对应边长的一半，向下取整，至少 1。Absolute 接受正整数像素。颜色格式默认继承输出。深度格式必须显式给出，Viewer 使用 Device 选定的格式。
- `AddColorOutput(newName, desc, previousName)` 继续绘制同一张图像。旧版本只允许此节点读取。相邻、无额外采样或深度需求的颜色延续合并到同一 Subpass。最终输出必须匹配当前 Backbuffer 并仅在最后一个范围使用。
- `AddTextureInput` 声明片元采样。用返回的纹理引用在 Execute 内调用 `context.GetTexture(texture)`。图内引用到 Reset 为止有效，Execute 只借用当前帧 View 和命令缓冲。绑定描述符后遵守 RHI 的冻结约定，重新创建图像时更新对应的描述符集。
- 在有效设备帧内调用一次 `Execute(device)`。中间图像按 FrameContext 隔离，只有 Backbuffer 从当前帧借用。图完成一次主渲染命令入队，帧结束和输出仍由 WSI 管理。IPass::Execute 不打开渲染范围、不单独提交。单线程录制，禁止递归执行。
- 录制失败后中止当前帧，清理已申请的呈现及提交资源，待 GPU 安全后 Reset。销毁图前确保关联命令已完成，图先于 Device 销毁。
- 首版仅支持 Graphics、每个节点至多一个颜色和一个深度附件、单采样 2D 图像。支持纯深度写、纯深度格式采样和已有深度附件测试。深度输入要求 Pipeline 禁止深度写。图外的材质纹理、网格、常量由原资源系统管理。

## 验证

基线提交为 `6f91c37`。从项目根目录执行。

```bash
cmake --preset linux-headless-debug -DBUILD_TESTING=ON
cmake --build --preset linux-headless-debug
ctest --test-dir build/linux/headless_debug -R spark_render_graph --output-on-failure
```

| 覆盖范围 | 本次 Linux Headless 验证 |
|---|---|
| U01–U28 | 公开接口验证拓扑、非法图、尺寸、裁剪、版本映射、合并、重置和查询。可独立运行 spark_render_graph_tests |
| V01–V06 | 真实离屏绘制、S04 采样合成、Vulkan Barrier 跟踪、纯深度三角形与采样、深度 LOAD 测试 |
| V07–V12 | 同范围半屏覆盖、深度丢弃、非合并 LOAD、重复采样同步、帧槽和 View 切换。V07 用局部清除隔离附件保留行为，实际混合另由 S08 UI 验证 |
| V13–V18 | 离屏尺寸重建、Pass 执行失败、创建与录制失败注入、重复执行、跨设备 Reset、入队与实际提交失败 |
| R01–R04、R07 | 原有 RenderSystem 与 Viewer 测试、共享几何、S00–S08 离屏出图、S04/S07/S08 开关 UI 的改动前后图像对照 |
| R05、R06 | 窗口交互、最小化恢复和移动设备实测留待目标平台验证。离屏重建不能替代窗口测试 |

本次 Linux Debug 使用 Mesa llvmpipe 和 Khronos 验证层，12 个 CTest 目标通过。640×360 第 3 帧，S04、S07、S08 的 UI 开关两组输出分别与同配置原图逐像素一致。S04 另将图测试在 CTest 工作目录生成的 `graph_s04.rgba` 与手写样例截图解码后的 RGBA8 对比，四通道完全一致。工作区外部模型与截图不提交。
