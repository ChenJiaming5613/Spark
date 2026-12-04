# Swapchain 资源与呈现同步拆分

本次改动移除 `Device::Backbuffer`，按 Granite 的职责划分管理原生 swapchain、图像封装、framebuffer 和呈现同步。以现有 `samples/clear` 验收，沿用 Vulkan 1.1、`ColorOnly` render pass、每帧一次 graphics 提交和现有 `bool` 错误传播。

## 资源归属

| 对象 | 持有方与职责 |
| --- | --- |
| `VkSwapchainKHR`、`std::vector<VkImage> m_swapchainImages` | `WSI` 创建和销毁 swapchain，并保存 Vulkan 返回的图像句柄。原生图像随 swapchain 销毁。 |
| `std::vector<ImageHandle> m_swapchainImages` | `Device` 按相同索引保存图像封装。每个 `Image` 借用原生 `VkImage`，保存格式、尺寸、变换、用途并持有对应的 `ImageView`。视图中的 `const Image*` 由该封装保证有效。 |
| `VkRenderPass`、framebuffer 缓存 | `Device` 在当前 swapchain 生命周期内复用单个 `ColorOnly` render pass，并按创建参数缓存 framebuffer。 |
| `m_presentWaitSemaphores` | `WSI` 为每张图像持有一个二值 semaphore。每次取图后，`Device` 获得本帧提交使用的句柄引用。 |
| Acquire semaphore | `WSI` 在取图成功后将句柄交给 `Device`。提交成功后由对应 `FrameContext::waitedAcquire` 持有，等该提交的 fence 完成后释放。 |

相关实现位于 [WSI](../engine/rhi/wsi.cpp)、[Device](../engine/rhi/device.cpp) 和 [Image](../engine/rhi/image.h)。

## 接口与调用方

保留公开的 `WSI::BeginFrame()`、`WSI::EndFrame()`、`Device::GetSwapchainView()`、`Device::GetSwapchainRenderPass(...)`、`Device::Submit(CommandBufferHandle&)` 和 `CommandBuffer::BeginRenderPass(const RenderPassInfo&)`。`Application` 和清屏示例继续使用现有流程，`Submit` 直接调用 `vkQueueSubmit`。

`Device` 的相关私有接口如下。

```cpp
bool InitSwapchain(std::span<const VkImage> images, VkExtent2D extent,
                   VkFormat format, VkSurfaceTransformFlagBitsKHR transform,
                   VkImageUsageFlags usage);
void DeinitSwapchain();

void SetSwapchainSync(uint32_t imageIndex, SemaphoreHandle acquire,
                      SemaphoreHandle presentWait);
SemaphoreHandle ConsumeReleaseSemaphore();

VkRenderPass RequestRenderPass(const RenderPassInfo& info);
VkFramebuffer RequestFramebuffer(VkRenderPass renderPass,
                                 const RenderPassInfo& info);
```

- `WSI::InitSwapchain()` 取得实际返回的图像列表，调用 `Device::InitSwapchain()` 创建图像封装和视图，再为每张图像分配一个 present-wait semaphore。任一步失败即返回 `false`，按依赖顺序清理已创建的对象。两侧的列表在初始化完成后按相同索引使用。
- `SetSwapchainSync()` 替代 `SetAcquireSemaphore()`。其前置条件是成功取图、索引有效、两个句柄有效且上一帧已完成接口交接。该调用登记当前图像，接收 acquire 和待 signal 的 present-wait 引用，并推进 frame serial。`ConsumeReleaseSemaphore()` 只交出已成功提交的句柄，成功消费后清除 Device 当前图像索引。
- `CommandBuffer::BeginRenderPass()` 先取得 render pass，再将其和 `RenderPassInfo` 交给 `RequestFramebuffer()`。缓存按 render pass、附件视图、framebuffer 宽高和层数匹配。当前宽高取自图像，层数固定为 1。创建失败返回 `VK_NULL_HANDLE` 并传播为 `BeginRenderPass()` 失败。缓存中的 framebuffer 先于所引用的视图销毁。
- `GetSwapchainView()` 根据本帧已取图的索引返回借用的视图。示例在本帧获取并使用视图，swapchain 清理后视图失效。帧推进、录制、提交、呈现和清理由同一渲染线程串行执行。

## 帧流程与清理

1. `WSI::BeginFrame()` 推进帧槽，确认对应 fence 后复用该帧槽，再分配 acquire semaphore 并调用 `vkAcquireNextImageKHR`。取图成功（含 `VK_SUBOPTIMAL_KHR`）后，按返回索引调用 `SetSwapchainSync()`。
2. 示例请求命令缓冲和 `ColorOnly` 的 `RenderPassInfo`，设置 `clearColor[0]`，录制 render pass 后调用 `Submit()`。同一次提交在命令实际访问 swapchain 的 stage 等待 acquire，并 signal 该图像的 present-wait semaphore。提交成功后才登记 release，acquire 转入 `waitedAcquire`。提交失败时保留清理所需的引用，并返回 `false`。
3. `WSI::EndFrame()` 取得 release 后调用 `vkQueuePresentKHR`。若没有成功提交则返回 `false`，跳过 present。`WSI` 的每图像槽在 present 返回后继续持有 semaphore，并保留错误路径所需的句柄。重新取到同一张图像后，后续提交通过 GPU 等待新的 acquire，才安全地再次 signal 该槽的 semaphore。CPU 收到取图结果和上一帧 graphics fence 完成，都不足以单独证明上一轮 present 已消费该 semaphore。
4. 本轮沿用现有失败即退出帧循环的行为，`VK_ERROR_OUT_OF_DATE_KHR` 走失败清理。退出时如有尚未被提交等待的 acquire，先提交等待以排空它。沿用现有 teardown 的设备空闲等待路径，检查等待结果并确保清理覆盖 graphics 和 present 相关使用。然后清理 framebuffer、render pass 和图像封装及视图，再由 `WSI` 销毁 swapchain 并释放呈现侧句柄。普通帧循环依赖帧槽 fence 和每图像 acquire，不增加全局等待。

## 清屏值与缓存

`RenderPassInfo::clearColor[0]` 随每次录制写入 `VkRenderPassBeginInfo::pClearValues`。修改颜色会改变这次清屏的结果，缓存仍使用已有 render pass 和对应图像的 framebuffer。附件是否采用 `VK_ATTACHMENT_LOAD_OP_CLEAR` 属于 render pass 配置，当前固定为清除唯一的颜色附件。

清屏值直接随 `BeginRenderPass(info)` 提交，接口无需独立 setter。本轮支持颜色附件。深度附件接入时可在同一结构中增加 `VkClearDepthStencilValue clearDepthStencil`，通过相同的录制路径传入。

## 验收

- 在受支持的 Windows 或 Android 环境运行现有 [清屏示例](../samples/clear/main.cpp)，启用 `VK_LAYER_KHRONOS_validation`。确认窗口连续呈现变化的颜色，并覆盖实际图像索引的复用。
- 用 Vulkan 调用记录或调试断点确认，单个 swapchain 生命周期内 `ColorOnly` render pass 只创建一次，每个实际使用的图像视图首次渲染时创建一个 framebuffer。随后循环使用相同视图时复用，即使每帧的清屏色不同。
- 确认正常退出没有 semaphore 复用或对象生命周期相关的验证错误。覆盖初始化失败，以及已取图但录制或提交失败的清理路径。检查 present 失败后退出，且清理按 framebuffer、视图、swapchain 的依赖顺序执行。

## Granite 参考

- 原生 swapchain 及图像列表由 WSI 保存，Device 创建借用原生图像的封装及视图。 [WSI 图像列表](https://github.com/Themaister/Granite/blob/1f0b30c25af1f3d113318c9b714fe75cceb03d7b/vulkan/wsi.hpp#L389-L391) · [Device 图像封装](https://github.com/Themaister/Granite/blob/1f0b30c25af1f3d113318c9b714fe75cceb03d7b/vulkan/device.cpp#L2395-L2406)
- Framebuffer 由 Device 侧的分配器查找，清屏值在命令录制时解析。 [FramebufferAllocator](https://github.com/Themaister/Granite/blob/1f0b30c25af1f3d113318c9b714fe75cceb03d7b/vulkan/render_pass.cpp#L996-L1024) · [清屏值](https://github.com/Themaister/Granite/blob/1f0b30c25af1f3d113318c9b714fe75cceb03d7b/vulkan/command_buffer.cpp#L1079-L1100)
- WSI 按图像索引跟踪呈现侧 semaphore。Spark 在该边界上复用每图像 semaphore，并保留即时提交。 [Granite 呈现同步](https://github.com/Themaister/Granite/blob/1f0b30c25af1f3d113318c9b714fe75cceb03d7b/vulkan/wsi.cpp#L1889-L1895)
