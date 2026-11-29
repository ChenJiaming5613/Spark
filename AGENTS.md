# Spark — AGENTS.md

## 1. 文档说明

本文档定义 Spark 项目的架构原则、开发规范、技术约束及 AI Coding Agent 的行为准则。

本文档适用于整个仓库。子目录中的 `AGENTS.md` 可以补充更具体的模块规范，但不得擅自违反全局架构约束。

规范性关键词：

- **MUST**：必须遵守。
- **MUST NOT**：严格禁止。
- **SHOULD**：原则上应当遵守，偏离时需要说明原因。
- **SHOULD NOT**：原则上不应采用。
- **MAY**：允许根据实际情况决定。

如果开发任务与本文档中的强制约束冲突，必须明确指出冲突，并获得用户确认，不得擅自修改既定架构。

## 2. 项目定位

Spark 是一个现代化、轻量级、跨平台、高性能的实时渲染框架。

项目的核心目标：

- 提供现代 Graphics API 的统一 RHI（Rendering Hardware Interface）抽象。
- 保持底层 GPU 操作的显式控制能力。
- 保持可预测的 CPU 和 GPU 性能。
- 尽可能减少不必要的抽象与运行时开销。
- 支持桌面平台和移动平台。
- 支持 Vulkan，并具备扩展至 D3D12 等现代 Graphics API 的能力。
- 为上层 Renderer、Render Graph 和现代渲染技术提供可靠的基础设施。

Spark 不以兼容传统 Graphics API 或降低所有底层图形编程复杂度为首要目标。

## 3. 核心设计原则

### 3.1 Explicit over Implicit

优先采用显式设计，而不是隐式行为。

- MUST 保持资源所有权、生命周期、同步和状态转换的明确性。
- MUST NOT 擅自引入隐式 GPU 同步。
- MUST NOT 擅自引入自动 Barrier 或资源状态跟踪机制。
- MUST NOT 在普通资源访问、命令录制或提交接口中隐藏高成本操作。
- SHOULD 允许调用者直接控制资源状态、Pipeline Stage、Memory Access 和 Queue Synchronization。

高级自动化机制可以由 Renderer 或 Render Graph 等上层模块提供，而不应无条件侵入底层 RHI。

### 3.2 Performance-oriented Design

性能是 Spark 的核心设计目标之一。

- SHOULD 减少渲染热路径中的原子操作。
- SHOULD 减少不必要的动态内存分配。
- SHOULD 减少不必要的对象拷贝和数据转换。
- SHOULD 减少不必要的锁竞争和 Cache Line Contention。
- SHOULD 避免冗余的资源状态跟踪。
- SHOULD 优先采用具有明确成本模型的接口。
- MUST NOT 为未经验证的性能收益牺牲正确性。
- MUST NOT 仅凭主观判断声称某种实现具有更高性能。

性能优化应当考虑实际调用频率、数据规模、目标平台及硬件架构。

### 3.3 Minimal Abstraction

抽象应当解决实际问题，而不是单纯增加架构层级。

- MUST NOT 为尚不存在的需求引入复杂基础设施。
- SHOULD 优先采用简单、明确、可维护的实现。
- SHOULD 避免重复封装已经具备合理抽象的接口。
- SHOULD 避免仅为消除少量重复代码而引入复杂模板或继承体系。
- MUST NOT 为追求形式上的设计模式而增加运行时开销。

### 3.4 Correctness First

正确性是性能优化的前提。

必须遵守：

- C++ Object Lifetime。
- C++ Memory Model。
- Graphics API Object Lifetime。
- GPU Execution Lifetime。
- Graphics API Synchronization Requirements。
- Graphics API External Synchronization Requirements。

不得通过忽略未定义行为、数据竞争或 GPU 同步要求来降低运行时开销。

## 4. 工程与模块架构

### 4.1 模块职责

Spark 当前的核心模块包括：

- `engine/utils`：基础工具及通用设施。
- `engine/rhi`：渲染硬件抽象及具体 Graphics API 后端。
- `engine/application`：应用程序框架、窗口及帧调度。
- `samples`：功能示例、接口使用示例及集成验证。
- `third_party`：第三方依赖。
- `android`：Android 平台工程。

### 4.2 模块依赖

- Utils MUST NOT 依赖 RHI 或 Application。
- RHI MUST NOT 依赖 Application、Renderer 或业务逻辑。
- Application MAY 依赖 RHI 和 Utils。
- Samples MAY 使用引擎公开接口。
- 底层模块 MUST NOT 反向依赖上层模块。
- MUST NOT 引入循环模块依赖。

新增模块时，应当明确其职责、依赖方向及公开接口。

### 4.3 第三方依赖

- SHOULD 优先使用项目已有的第三方依赖。
- MUST NOT 在未获得用户确认的情况下引入新的第三方库。
- MUST NOT 随意修改第三方库源码。
- MUST NOT 擅自升级第三方依赖版本或修改 Git Submodule 引用。
- 第三方库的实现细节 SHOULD 尽可能限制在所属模块内部。

## 5. RHI 架构

### 5.1 公共接口与后端实现

RHI 采用抽象接口与具体 Graphics API 后端分离的设计。

- 公共抽象接口使用 `I` 前缀，例如 `IDevice`、`ITexture`、`ICommandList`。
- 具体后端实现使用对应的 Backend Namespace。
- 公共 RHI 接口 SHOULD 保持 Backend-independent。
- 后端实现负责将 RHI 操作映射到具体 Graphics API。
- Backend Selection SHOULD 在对象创建阶段完成。
- MUST NOT 在渲染热路径中引入不必要的 Graphics API 类型判断。

例如：

```cpp
namespace spark::rhi
{
    class IDevice;
    class ITexture;
    class ICommandList;
}

namespace spark::rhi::vk
{
    class Device;
    class Texture;
    class CommandList;
}
```

### 5.2 Native Interoperability

RHI 应当保留访问底层 Graphics API 的能力。

- MAY 通过明确设计的 Native Handle 接口暴露底层对象。
- MUST 明确 Native Handle 的所有权和有效期。
- MUST NOT 将 Backend-specific 类型随意传播至公共 RHI 接口。
- MUST NOT 通过 Native Handle 绕过既定生命周期和同步契约。

### 5.3 Feature and Capability

- SHOULD 通过 Feature、Capability 和 Limits 描述设备能力。
- MUST NOT 仅通过 Graphics API Version 推断所有功能是否可用。
- MUST NOT 假设不同 GPU、驱动或平台具有完全一致的能力。
- 新增可选功能时，必须考虑能力查询、启用条件及不支持时的行为。
- 不得在未获得用户确认的情况下提高项目的最低硬件或 Graphics API 要求。

## 6. 所有权与生命周期

### 6.1 基本原则

Spark 使用以下所有权模型：

**Explicit Lifetime Hierarchy + Intrusive Reference Counting + Non-owning Parent Dependencies**

即：

- 显式的层级生命周期。
- 侵入式引用计数管理共享所有权。
- 非拥有引用管理父级依赖。

对象之间存在依赖关系，不代表对象之间存在所有权关系。

引用计数不是解决所有生命周期问题的通用机制。

### 6.2 生命周期层级

RHI 对象遵循以下基本生命周期层级：

```text
Context
  └── Device
       ├── Queue
       ├── SwapChain
       ├── CommandList
       ├── Fence
       ├── Semaphore
       ├── Texture
       ├── Buffer
       └── Other RHI Resources
```

父级对象 MUST 在所有依赖它的子级对象存活期间保持有效。

基本生命周期约束：

```text
Lifetime(Resource) ⊆ Lifetime(Device)
Lifetime(Device)   ⊆ Lifetime(Context)
```

调用者或上层所有者负责保证正确的创建、使用及销毁顺序。

对象销毁过程中使用的父级基础设施也必须保持有效。

### 6.3 父级依赖必须是非拥有关系

子级对象 MUST NOT 通过强引用延长父级对象的生命周期。

父级依赖 MUST 使用非拥有引用或非拥有指针表示。

正确示例：

```cpp
class Device
{
private:
    IContext& m_context;
};

class Texture
{
private:
    Device& m_device;
};

class CommandList
{
private:
    Device& m_device;
};
```

禁止示例：

```cpp
class Device
{
private:
    ContextHandle m_context;
};

class Texture
{
private:
    DeviceHandle m_device;
};
```

除非用户明确批准修改所有权模型，否则：

- MUST NOT 将父级引用替换为 Owning Handle。
- MUST NOT 为所谓的生命周期安全擅自增加父级对象的引用计数。
- MUST NOT 引入共享 DeviceState、Shared Context 或其他用于延长父级生命周期的控制块。
- MUST NOT 将借用关系解释为共享所有权关系。

如果发现生命周期风险，应当优先检查调用者是否违反生命周期契约，而不是直接改变所有权模型。

### 6.4 所有权类型约定

| 类型 | 所有权语义 |
|---|---|
| `T&` | 非拥有、不可为空的借用引用 |
| `T*` | 非拥有、允许为空的借用指针 |
| `const T&` | 非拥有、只读访问 |
| `RefCountPtr<T>` | 侵入式共享所有权 |
| `std::unique_ptr<T>` | 独占所有权 |
| Value Member | 直接拥有对象 |
| Native Handle | 根据具体接口契约确定 |

裸指针默认不表达所有权。

如果某个接口存在所有权转移行为，必须通过类型、命名或接口文档明确表达。

### 6.5 函数参数与所有权

仅临时访问对象的函数 SHOULD 使用引用或裸指针：

```cpp
void UseTexture(ITexture& texture);
void UseOptionalTexture(ITexture* texture);
```

需要持有共享所有权的函数 MAY 使用 Handle：

```cpp
void SetTexture(TextureHandle texture)
{
    m_texture = std::move(texture);
}
```

创建并返回引用计数对象的工厂接口 SHOULD 返回对应的 Handle：

```cpp
TextureHandle CreateTexture(const TextureDesc& desc);
```

- MUST NOT 在不需要获取所有权的情况下按值传递 Handle。
- MUST NOT 为短期访问对象执行不必要的 AddRef 和 Release。
- MUST NOT 将借用指针保存至超过其有效期的异步任务中。
- MUST 明确跨线程、跨帧及异步操作中的对象生命周期。

### 6.6 循环引用

循环强引用是禁止的。

尤其需要注意：

```text
Device
  └── PendingSubmission
       └── CommandListHandle
            └── DeviceHandle
```

上述结构会形成循环强引用。

CommandList 对 Device 的依赖应当保持为非拥有关系。

引用计数不能自动解决循环引用问题。

### 6.7 生命周期诊断

SHOULD 在 Debug 或 Validation 模式下检测：

- 父级对象早于子级对象销毁。
- Device 销毁时仍存在依赖它的外部资源。
- Context 销毁时仍存在依赖它的 Device。
- 非法的所有权转移。
- 引用计数使用错误。

MAY 使用 Live Object Tracking、Debug Counter 或 Assert 实现诊断。

Debug-only 诊断 SHOULD 不引入 Release Build 中不必要的运行时开销。

诊断机制不能替代实际的线程同步和生命周期契约。

## 7. 侵入式引用计数

### 7.1 基础设施

Spark 使用自身的侵入式引用计数机制：

- `IRefCounted`
- `RefCounter<T>`
- `RefCountPtr<T>`

引用计数基础设施位于：

```text
engine/utils/ref_count.h
```

- MUST 优先使用现有引用计数基础设施。
- MUST NOT 为 RHI 对象引入 `std::shared_ptr`。
- MUST NOT 重复实现功能等价的引用计数系统。
- MUST NOT 在未获得用户确认的情况下改变引用计数的初始值或所有权获取语义。

### 7.2 Retain 与 Adopt

必须严格区分：

- Retain：获取一个新的强引用，需要增加引用计数。
- Adopt：接管一个已经存在的强引用，不增加引用计数。
- Borrow：临时访问对象，不增加引用计数。
- Transfer：转移已有所有权，不增加引用计数。

使用现有 `RefCountPtr` 接口前，必须检查其实际实现及所有权语义。

不得根据函数名称推测其引用计数行为。

### 7.3 引用计数性能

- 拷贝 Handle 时增加引用计数。
- 移动 Handle 时 SHOULD 只转移所有权。
- 析构 Handle 时释放引用计数。
- SHOULD 避免不必要的 Handle 拷贝。
- SHOULD 避免渲染热路径中的原子引用计数操作。
- 原子操作的 Memory Order 应当满足 C++ Memory Model，而不是无条件采用最强或最弱的内存序。
- 修改引用计数算法时，必须验证并发正确性。

### 7.4 线程安全

引用计数的原子性不代表对象本身是线程安全的。

- 不同 Handle 可以在满足对象生命周期要求的情况下并发持有和释放同一对象。
- 同一个 Handle 实例的并发读写需要外部同步。
- MUST NOT 通过可能已经失效的裸指针重新获取强引用。
- MUST NOT 将 GetRefCount 的返回值作为并发生命周期安全的依据。
- RHI 对象内部状态的线程安全性必须由各对象独立定义。

## 8. CPU 与 GPU 生命周期

### 8.1 生命周期分离

必须区分：

1. CPU Object Lifetime。
2. Parent Dependency Lifetime。
3. GPU Execution Lifetime。

CPU 引用计数归零，不代表 GPU 已经完成对该资源的访问。

MUST NOT 将 CPU 引用计数机制作为 GPU 资源销毁安全性的唯一依据。

### 8.2 GPU 资源有效性

- GPU 正在使用的 Native Resource MUST 保持有效。
- Pending CommandBuffer MUST NOT 被非法 Reset、Free 或重新录制。
- CommandPool MUST NOT 在其 CommandBuffer 仍处于 Pending 状态时被非法销毁或重置。
- Fence、Semaphore 及其他同步对象必须满足对应 Graphics API 的生命周期要求。
- 资源销毁必须满足所有相关 Queue 的执行完成条件。

### 8.3 资源跟踪策略

- MUST NOT 擅自引入逐 Draw、逐 Dispatch 或逐资源绑定的自动强引用跟踪。
- MUST NOT 默认认为 CommandList 持有资源的所有权。
- MUST 明确 Command Recording 和 GPU Execution 期间资源有效性的责任方。
- MAY 在经过用户确认后引入 Submission-level Resource Tracking 或 Deferred Deletion。
- Render Graph 等上层模块 MAY 提供自动资源生命周期管理。

任何 Deferred Deletion 机制都必须具有可靠的 GPU Completion 判断依据。

### 8.4 Submission Retirement

Submission 回收必须基于已经确认的 GPU Completion。

- MUST NOT 将缺少 Fence 的 Submission 直接视为已完成。
- MUST NOT 仅根据 CPU 帧号判断 GPU 已完成执行。
- MUST NOT 在 GPU 仍可能访问对象时释放 PendingSubmission 所持有的必要资源。
- MUST 考虑 Fence 重用、Reset 和 Submission Completion 之间的关系。
- 多 Queue 场景下，必须考虑各 Queue 独立的完成状态。

## 9. GPU 同步与资源状态

### 9.1 显式同步

Spark 优先采用显式 GPU 同步模型。

- MUST NOT 擅自引入自动 Resource State Tracking。
- MUST NOT 擅自插入隐式 Barrier。
- MUST NOT 在普通接口内部隐藏 GPU Wait。
- MUST NOT 为简化实现而无条件调用 Device Wait Idle 或 Queue Wait Idle。
- SHOULD 允许调用者明确控制执行依赖与内存依赖。

### 9.2 Barrier 抽象

设计资源 Barrier 接口时，应当考虑：

- Pipeline Stage。
- Memory Access。
- Texture Layout。
- Resource Subresource Range。
- Queue Ownership Transfer。
- Global Memory Dependency。

MUST NOT 将 Texture Layout 与完整的资源同步语义混为一谈。

Barrier 抽象 SHOULD 考虑 Vulkan 与 D3D12 的同步模型差异，并保留必要的显式控制能力。

### 9.3 Queue 与 Command Recording

- CommandBuffer 与 CommandPool 的 Queue Family 必须兼容。
- Queue Submission 必须满足对应后端的 External Synchronization 要求。
- MUST NOT 假设 CommandList 或 CommandPool 天然支持并发访问。
- SHOULD 为未来的多线程 Command Recording 保留合理的扩展空间。
- SHOULD 避免不必要的全局 CommandPool 和全局锁。
- 不得在未明确需求的情况下提前引入复杂的多线程调度系统。

## 10. Vulkan 后端

### 10.1 Vulkan 版本

Vulkan 1.1 是 Spark 的基础兼容目标。

- MUST 保持基础功能在满足项目最低能力要求的 Vulkan 1.1 设备上可用。
- MUST NOT 擅自提高最低 Vulkan API Version。
- MUST 查询并正确启用实际使用的 Device Feature 和 Extension。
- MUST NOT 将更高版本的 Vulkan Core Feature 无条件用于 Vulkan 1.1 路径。

### 10.2 可选现代功能

以下功能不得无条件成为基础 RHI 的硬性要求：

- Timeline Semaphore。
- Synchronization2。
- Dynamic Rendering。
- Descriptor Indexing。
- Buffer Device Address。
- Mesh Shader。
- Ray Tracing。

对于可选功能：

- 必须查询对应 Feature 和 Extension。
- 必须明确功能启用条件。
- 必须明确不支持该功能时的行为。
- 基础功能不得因可选功能不可用而无故失效。

对于确实依赖特定硬件能力的高级功能，可以明确声明该功能不可用，而不是强制实现低效的兼容方案。

### 10.3 Vulkan 对象管理

- MUST 遵守 Vulkan Object Lifetime Requirements。
- MUST 遵守 Vulkan External Synchronization Requirements。
- MUST 正确处理 Vulkan 对象的创建失败及销毁顺序。
- MUST NOT 重复销毁 Native Object。
- MUST 明确外部传入或包装的 Native Object 是否拥有销毁权。
- SwapChain Image 等非拥有资源 MUST NOT 被错误地当作普通自有资源销毁。

### 10.4 Vulkan 性能

- SHOULD 减少不必要的 Pipeline Barrier。
- SHOULD 减少不必要的 Queue Submission。
- SHOULD 减少不必要的 GPU Stall。
- SHOULD 避免过度保守的同步范围。
- SHOULD 考虑 CommandPool 和 DescriptorPool 的复用。
- MUST NOT 为减少同步开销而省略必要的执行依赖或内存依赖。

## 11. 跨平台与移动端

### 11.1 平台支持

Spark 当前重点支持：

- Windows。
- Android。

- MUST NOT 无条件引入 Windows-specific API 至公共模块。
- MUST NOT 无条件引入 Android-specific API 至公共模块。
- 平台相关实现 SHOULD 限制在对应平台层或后端内部。
- MUST NOT 在未获得用户确认的情况下移除已有平台支持。

### 11.2 移动 GPU

开发 Vulkan 后端时，需要考虑移动 GPU，尤其是 Tile-Based Rendering 架构的特点。

SHOULD 关注：

- External Memory Bandwidth。
- Attachment Load / Store Operations。
- Transient Attachment。
- Lazily Allocated Memory。
- RenderPass 和 Subpass。
- Tile Memory。
- Pipeline Barrier 对移动 GPU 的影响。
- CPU 和 GPU 功耗。

MUST NOT 假设桌面 GPU 上有效的优化一定适用于移动 GPU。

MUST NOT 因引入 Dynamic Rendering 等现代功能而无条件移除移动端需要的 RenderPass 或 Subpass 路径。

MUST NOT 假设所有移动 GPU 都具有相同的 Tile Memory 行为。

## 12. Application 与上层模块

Application 层主要负责：

- 应用程序生命周期。
- 窗口与事件管理。
- Frame Scheduling。
- SwapChain 生命周期。
- Frame Synchronization。
- 调用上层渲染逻辑。

Application MUST NOT 成为具体渲染算法的实现层。

- SHOULD 避免在通用 Frame Loop 中硬编码特定渲染算法的资源状态。
- SHOULD 将具体 Rendering Policy 交给 Renderer 或 Sample。
- MUST NOT 使 RHI 反向依赖 Application。
- MUST 明确 SwapChain Recreation 和应用程序退出时的 GPU 同步要求。

## 13. C++ 编码规范

### 13.1 语言标准

- 使用 C++20。
- 优先使用标准 C++ 特性。
- MUST NOT 在未获得用户确认的情况下提高 C++ Language Standard。
- SHOULD 避免不必要的编译器专有扩展。

### 13.2 命名与格式

- MUST 遵循项目已有的命名规范。
- MUST 遵循 `.clang-format`。
- SHOULD 遵循 `.clang-tidy` 中已启用的规则。
- 接口类使用 `I` 前缀。
- 具体后端类使用对应 Namespace 区分。
- 成员变量遵循项目已有的 `m_` 命名方式。
- 文件命名遵循现有模块约定。
- MUST NOT 在功能修改中擅自执行全项目命名重构或格式化。

### 13.3 类型与接口

- SHOULD 使用明确的类型表达所有权和资源语义。
- SHOULD 在适当场景使用 `enum class`。
- SHOULD 保持 Const Correctness。
- SHOULD 在适当场景使用 `noexcept` 和 `[[nodiscard]]`。
- SHOULD 使用 RAII 管理拥有的资源。
- SHOULD 使用标准库工具替代不必要的手写通用逻辑。
- MUST NOT 滥用 `reinterpret_cast`。
- MUST NOT 通过不安全的类型转换绕过接口约束。

### 13.4 错误处理

- MUST 检查可能失败的 Graphics API 操作。
- MUST 正确处理部分初始化失败时的资源清理。
- MUST NOT 使用 Assert 代替必要的运行时错误处理。
- MUST NOT 忽略关键 Graphics API 返回值。
- SHOULD 使用项目已有的日志和错误处理机制。
- MUST NOT 擅自改变项目的整体错误处理策略。

### 13.5 注释

注释应当解释：

- 非显而易见的设计原因。
- 所有权及生命周期契约。
- GPU 同步要求。
- 平台差异。
- 特殊性能优化。
- Graphics API 的限制条件。

SHOULD 避免仅重复代码行为的无意义注释。

## 14. CMake 与构建系统

- 使用项目现有的 CMake 构建体系。
- SHOULD 使用 Modern Target-based CMake。
- SHOULD 使用 `target_link_libraries`、`target_include_directories` 等 Target-level 配置。
- MUST 正确区分 `PRIVATE`、`PUBLIC` 和 `INTERFACE`。
- MUST NOT 无故污染全局编译选项、宏定义或 Include Path。
- MUST NOT 擅自修改项目的最低 CMake 版本。
- MUST 保持已有 CMake Presets 和平台构建路径有效。
- MUST NOT 引入开发者本机的绝对路径。
- 新增源码时，应当检查对应 Target 是否正确包含该文件。

## 15. 测试与验证

### 15.1 基础设施测试

引用计数等基础设施 SHOULD 使用项目现有的 Catch2 测试框架进行验证。

重点覆盖：

- 引用计数初始化。
- Retain、Adopt 和 Borrow 语义。
- 拷贝与移动。
- 自赋值。
- 类型转换。
- 最后一次引用释放。
- 并发引用计数操作。
- 对象销毁行为。

### 15.2 RHI 验证

新增或修改 RHI 功能时，SHOULD 通过相应的 Sample 或集成测试验证。

重点关注：

- Native Object 创建和销毁。
- CPU 对象生命周期。
- 父级依赖生命周期。
- GPU 执行生命周期。
- CommandList 状态转换。
- Queue Submission。
- Fence 和 Semaphore 使用。
- SwapChain Recreation。
- Vulkan Validation Layer 报告。

### 15.3 验证真实性

- MUST NOT 声称未经实际执行的测试已经通过。
- MUST NOT 声称未经实际编译的代码能够成功构建。
- MUST NOT 声称未经测量的优化已经提升性能。
- 如果无法执行构建或测试，必须明确说明限制及尚未验证的内容。

## 16. AI Coding Agent 行为规范

### 16.1 修改前

执行代码修改前，必须：

1. 阅读适用范围内的 AGENTS.md。
2. 阅读目标文件及相关接口。
3. 理解现有模块职责和依赖关系。
4. 确认对象所有权及生命周期。
5. 确认 Graphics API 和平台兼容性要求。
6. 确认修改是否涉及既定架构决策。

不得在未理解现有实现的情况下直接引入新的抽象或重构。

### 16.2 修改过程中

- MUST 将修改范围限制在当前任务及其必要依赖。
- MUST 保留与当前任务无关的用户修改。
- MUST NOT 擅自重构无关模块。
- MUST NOT 擅自删除现有功能。
- MUST NOT 擅自改变公共 API 的所有权语义。
- MUST NOT 擅自改变 GPU 同步模型。
- MUST NOT 擅自改变资源状态管理策略。
- MUST NOT 擅自提高平台、语言或 Graphics API 的最低版本。
- MUST NOT 为通过编译而使用不安全的类型转换或忽略错误。
- MUST NOT 使用空实现、伪造返回值或静默忽略错误来掩盖未完成的功能。

发现与当前任务无关的问题时，应当报告问题，而不是擅自扩大修改范围。

### 16.3 架构变更

以下修改必须获得用户明确确认：

- 修改 Context、Device 和 Resource 的所有权关系。
- 修改引用计数基础设施的核心语义。
- 引入新的自动资源跟踪机制。
- 引入自动 Barrier 或隐式同步机制。
- 引入新的全局对象、Singleton 或共享控制块。
- 修改 RHI 的核心抽象模型。
- 修改主要模块依赖方向。
- 引入新的第三方依赖。
- 提高最低平台或 Graphics API 版本。
- 大规模重构公共接口。

不得以提高安全性、性能、通用性或可维护性为由，未经确认直接违反既定架构约束。

### 16.4 修改后

完成修改后，必须检查：

1. 是否符合本文档中的强制约束。
2. 是否引入新的所有权关系。
3. 是否引入循环引用。
4. 是否存在 CPU 或 GPU 生命周期问题。
5. 是否存在不必要的引用计数操作。
6. 是否存在隐式 GPU 同步。
7. 是否影响 Vulkan 1.1 兼容性。
8. 是否影响 Windows 或 Android 平台。
9. 是否存在不必要的运行时开销。
10. 是否需要补充测试或接口文档。

在环境允许时，应当执行相关构建和测试。

### 16.5 结果报告

完成任务后，应当明确说明：

- 修改了哪些文件。
- 实现了哪些功能。
- 是否改变公共接口。
- 是否影响所有权、生命周期或同步行为。
- 执行了哪些构建和测试。
- 哪些内容尚未验证。
- 是否存在已知限制或需要用户决策的问题。

不得隐瞒失败、未完成事项或未经验证的假设。

## 17. 架构决策的维护

本文档用于记录长期有效的架构约束，而不是临时任务列表。

- MUST NOT 为使当前实现符合规范而擅自降低规范要求。
- MUST NOT 因某个历史实现违反规范，就认为该实现自动具有更高优先级。
- 发现现有代码与规范冲突时，应当明确报告。
- 修改本文档中的核心架构约束必须获得用户确认。
- 复杂架构决策 MAY 通过 ADR（Architecture Decision Record）记录其背景、备选方案和决策依据。

项目应当在保持正确性、显式控制和性能可预测性的前提下逐步演进。
