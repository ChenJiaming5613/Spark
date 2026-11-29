#pragma once

#include "graphics_api.h"
#include "window.h"

#include <cstdint>
#include <memory>
#include <span>
#include <utility>

namespace spark::rhi {

template <class T>
using RefCountPtr = std::shared_ptr<T>;

template <class T, class... Args>
RefCountPtr<T> MakeRefCount(Args&&... args)
{
    return std::make_shared<T>(std::forward<Args>(args)...);
}

class IResource
{
public:
    virtual ~IResource() = default;

    virtual void* GetNativeObject() const { return nullptr; }

    IResource(const IResource&)            = delete;
    IResource& operator=(const IResource&) = delete;

protected:
    IResource() = default;
};

struct Color
{
    float r;
    float g;
    float b;
    float a;
};

enum class TextureLayout
{
    eUndefined,
    eTransferDst,
    ePresentSrc,
    eColorAttachment,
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

enum class StageFlags : uint32_t
{
    eNone            = 0,
    eTransfer        = 1u << 0,
    eColorAttachment = 1u << 1,
};

inline StageFlags operator|(StageFlags a, StageFlags b)
{
    return static_cast<StageFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

enum class QueueType
{
    eGraphics,
    eCompute,
    eTransfer,
};

enum class SemaphoreType : uint8_t
{
    eBinary,
};

struct SemaphoreDesc
{
    SemaphoreType type = SemaphoreType::eBinary;
};

struct FenceDesc
{
};

struct SemaphoreSubmitDesc
{
    RefCountPtr<class ISemaphore> semaphore;
    StageFlags                    stages = StageFlags::eNone;
};

struct QueueSubmitDesc
{
    std::span<const SemaphoreSubmitDesc>      waitSemaphores;
    std::span<const RefCountPtr<class ICommandList>> commandLists;
    std::span<const SemaphoreSubmitDesc>      signalSemaphores;
    RefCountPtr<class IFence>                 signalFence;
};

enum class SwapChainFormat
{
    eBT709_G22_8BIT,
    eBT709_G22_10BIT,
    eBT2020_G2084_10BIT,
};

enum class SwapChainFlags : uint32_t
{
    eNone   = 0,
    eVSync  = 1u << 0,
    eTearing = 1u << 1,
};

inline SwapChainFlags operator|(SwapChainFlags a, SwapChainFlags b)
{
    return static_cast<SwapChainFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline bool HasFlag(SwapChainFlags value, SwapChainFlags flag)
{
    return (static_cast<uint32_t>(value) & static_cast<uint32_t>(flag)) != 0;
}

class IQueue;
using QueueHandle = RefCountPtr<IQueue>;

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

class IQueue : public IResource
{
public:
    virtual QueueType GetType() const = 0;
};

class IContext : public IResource
{
public:
    virtual GraphicsAPI       GetGraphicsAPI() const     = 0;
    virtual const ContextDesc& GetDesc() const           = 0;

    virtual QueueHandle GetQueue(QueueType type, uint32_t index = 0) = 0;

    virtual void* GetNativeInstance() const       = 0;
    virtual void* GetNativePhysicalDevice() const = 0;
    virtual void* GetNativeDevice() const         = 0;
};

struct SwapChainDesc
{
    IWindow*    window         = nullptr;
    QueueHandle presentQueue;

    uint32_t        width        = 0;
    uint32_t        height       = 0;
    uint32_t        textureNum   = 3;
    uint32_t        queuedFrames = 2;

    SwapChainFormat format = SwapChainFormat::eBT709_G22_8BIT;
    SwapChainFlags  flags  = SwapChainFlags::eVSync;
};

class IDevice : public IResource
{
public:
    virtual CommandListHandle CreateCommandList(const QueueHandle& queue) = 0;
    virtual SemaphoreHandle   CreateBinarySemaphore(const SemaphoreDesc& desc) = 0;
    virtual FenceHandle       CreateFence(const FenceDesc& desc)          = 0;
    virtual SwapChainHandle   CreateSwapChain(const SwapChainDesc& desc)  = 0;

    virtual TextureHandle CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage,
                                                       TextureLayout initialLayout) = 0;

    virtual void Submit(const QueueHandle& queue, const QueueSubmitDesc& desc) = 0;
    virtual void WaitIdle() = 0;

    virtual IContext& GetContext() = 0;
};

class ICommandList : public IResource
{
public:
    virtual void Open()  = 0;
    virtual void Close() = 0;

    virtual void ClearColorTexture(const TextureHandle& texture, const Color& clearValue) = 0;

    virtual void TransitionTextureLayout(const TextureHandle& texture, TextureLayout oldLayout,
                                         TextureLayout newLayout) = 0;
};

class ITexture : public IResource
{
public:
    virtual const TextureDesc& GetDesc() const        = 0;
    virtual void*              GetNativeImage() const = 0;
    virtual TextureLayout      GetLayout() const      = 0;
};

class IFence : public IResource
{
public:
    virtual uint64_t GetCompletedValue() const = 0;
    virtual void     Wait(uint64_t value)      = 0;
};

class ISemaphore : public IResource
{
};

struct Frame
{
    TextureHandle texture;
    TextureLayout layout     = TextureLayout::eUndefined;
    uint32_t      imageIndex = 0;
};

class ISwapChain : public IResource
{
public:
    virtual bool Acquire(Frame& outFrame, const SemaphoreHandle& acquireSemaphore) = 0;

    virtual bool Present(const Frame& frame, const SemaphoreHandle& releaseSemaphore, uint64_t presentId = 0) = 0;

    virtual bool Resize(uint32_t width, uint32_t height) = 0;

    virtual bool NeedsRebuild() const = 0;

    virtual uint32_t GetImageCount() const = 0;
    virtual Extent2D GetExtent() const     = 0;
};

ContextHandle   CreateContext(const ContextDesc& desc);
DeviceHandle    CreateDevice(const ContextHandle& context);
SwapChainHandle CreateSwapChain(const DeviceHandle& device, const SwapChainDesc& desc);

}  // namespace spark::rhi
