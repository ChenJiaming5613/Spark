#pragma once

#include "graphics_api.h"
#include "window.h"
#include "utils/ref_count.h"

#include <cstdint>
#include <vector>

namespace spark::rhi {

using spark::IRefCounted;
using spark::RefCountPtr;

struct Color
{
    float r;
    float g;
    float b;
    float a;
};

enum class TextureLayout : uint8_t
{
    Undefined,
    TransferDst,
    PresentSrc,
    ColorAttachment,
};

struct TextureDesc
{
    uint32_t width       = 0;
    uint32_t height      = 0;
    uint32_t mipLevels   = 1;
    uint32_t arrayLayers = 1;
    int32_t  format      = 0;
};

struct Extent2D
{
    uint32_t width  = 0;
    uint32_t height = 0;
};

enum class StageFlags : uint8_t
{
    None            = 0,
    Transfer        = 1U << 0,
    ColorAttachment = 1U << 1,
};

inline StageFlags operator|(StageFlags a, StageFlags b)
{
    return static_cast<StageFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

enum class QueueType : uint8_t
{
    Graphics,
    Compute,
    Transfer,
};

enum class SemaphoreType : uint8_t
{
    Binary,
};

struct SemaphoreDesc
{
    SemaphoreType type = SemaphoreType::Binary;
};

struct FenceDesc
{
};

class IQueue
{
public:
    virtual ~IQueue() = default;

    virtual QueueType GetType() const        = 0;
    virtual void*     GetNativeQueue() const = 0;
};

class IContext;
using ContextHandle = RefCountPtr<IContext>;

class IDevice;
using DeviceHandle = RefCountPtr<IDevice>;

class ICommandList;
using CommandListHandle = RefCountPtr<ICommandList>;

class ITexture;
using TextureHandle = RefCountPtr<ITexture>;

class IFence;
using FenceHandle = RefCountPtr<IFence>;

class ISemaphore;
using SemaphoreHandle = RefCountPtr<ISemaphore>;

class ISwapChain;
using SwapChainHandle = RefCountPtr<ISwapChain>;

enum class SwapChainFormat : uint8_t
{
    BT709_G22_8BIT,
    BT709_G22_10BIT,
    BT2020_G2084_10BIT,
};

enum class SwapChainFlags : uint8_t
{
    None    = 0,
    VSync   = 1U << 0,
    Tearing = 1U << 1,
};

inline SwapChainFlags operator|(SwapChainFlags a, SwapChainFlags b)
{
    return static_cast<SwapChainFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline bool HasFlag(SwapChainFlags value, SwapChainFlags flag)
{
    return (static_cast<uint32_t>(value) & static_cast<uint32_t>(flag)) != 0;
}

struct SemaphoreSubmitDesc
{
    SemaphoreHandle semaphore;
    StageFlags      stages = StageFlags::None;
};

struct QueueSubmitDesc
{
    std::vector<CommandListHandle>   commandLists;
    std::vector<SemaphoreSubmitDesc> waitSemaphores;
    std::vector<SemaphoreSubmitDesc> signalSemaphores;
    FenceHandle                      signalFence;
};

class IContext : public IRefCounted
{
public:
    virtual GraphicsAPI        GetGraphicsAPI() const = 0;
    virtual const ContextDesc& GetDesc() const        = 0;

    virtual IQueue& GetQueue(QueueType type, uint32_t index = 0) = 0;

    virtual void* GetNativeInstance() const       = 0;
    virtual void* GetNativePhysicalDevice() const = 0;
    virtual void* GetNativeDevice() const         = 0;
};

struct SwapChainDesc
{
    IWindow* window       = nullptr;
    IQueue*  presentQueue = nullptr;

    uint32_t width        = 0;
    uint32_t height       = 0;
    uint32_t textureNum   = 3;
    uint32_t queuedFrames = 2;

    SwapChainFormat format = SwapChainFormat::BT709_G22_8BIT;
    SwapChainFlags  flags  = SwapChainFlags::VSync;
};

class IDevice : public IRefCounted
{
public:
    virtual CommandListHandle CreateCommandList(IQueue& queue)                 = 0;
    virtual SemaphoreHandle   CreateBinarySemaphore(const SemaphoreDesc& desc) = 0;
    virtual FenceHandle       CreateFence(const FenceDesc& desc)               = 0;
    virtual SwapChainHandle   CreateSwapChain(const SwapChainDesc& desc)       = 0;

    virtual TextureHandle CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage, TextureLayout initialLayout) = 0;

    virtual void Submit(IQueue& queue, QueueSubmitDesc&& desc) = 0;
    virtual void RetireSubmissions()                           = 0;
    virtual void WaitIdle()                                    = 0;

    virtual void BeginFrame(uint32_t frameIndex, SemaphoreHandle acquireSemaphore, SemaphoreHandle releaseSemaphore, FenceHandle frameFence) = 0;

    virtual CommandListHandle RequestCommandList() = 0;

    virtual void Submit(CommandListHandle& cmd) = 0;

    virtual void EndFrame() = 0;

    virtual IContext& GetContext() = 0;

    virtual void* GetNativeDevice() const = 0;
};

class ICommandList : public IRefCounted
{
public:
    virtual void Open()  = 0;
    virtual void Close() = 0;

    virtual void ClearColorTexture(ITexture& texture, const Color& clearValue) = 0;

    virtual void TransitionTextureLayout(ITexture& texture, TextureLayout oldLayout, TextureLayout newLayout) = 0;
};

class ITexture : public IRefCounted
{
public:
    virtual const TextureDesc& GetDesc() const        = 0;
    virtual TextureLayout      GetLayout() const      = 0;
    virtual void*              GetNativeImage() const = 0;
};

class IFence : public IRefCounted
{
public:
    virtual uint64_t GetCompletedValue() const = 0;
    virtual void     Wait(uint64_t value)      = 0;
};

class ISemaphore : public IRefCounted
{
};

struct Frame
{
    TextureHandle texture;
    TextureLayout layout     = TextureLayout::Undefined;
    uint32_t      imageIndex = 0;
};

class ISwapChain : public IRefCounted
{
public:
    virtual bool Acquire(Frame& outFrame, ISemaphore& acquireSemaphore) = 0;

    virtual bool Present(const Frame& frame, ISemaphore& releaseSemaphore, uint64_t presentId = 0) = 0;

    virtual bool Resize(uint32_t width, uint32_t height) = 0;

    virtual bool NeedsRebuild() const = 0;

    virtual uint32_t GetImageCount() const = 0;
    virtual Extent2D GetExtent() const     = 0;
};

ContextHandle   CreateContext(const ContextDesc& desc);
DeviceHandle    CreateDevice(IContext& context);
SwapChainHandle CreateSwapChain(IDevice& device, const SwapChainDesc& desc);

}  // namespace spark::rhi
