#pragma once
#include <cstdint>
#include <memory>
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

    // Vulkan handles may need reinterpret_cast to uint64_t.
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
    int32_t  format      = 0;  // VkFormat
};


class IDevice;
using DeviceHandle = RefCountPtr<IDevice>;
class ICommandList;
using CommandListHandle = RefCountPtr<ICommandList>;
class ITexture;
using TextureHandle = RefCountPtr<ITexture>;
class IFence;
using FenceHandle = RefCountPtr<IFence>;
class ISwapChain;
using SwapChainHandle = RefCountPtr<ISwapChain>;

struct DeviceDesc
{
    void*    nativeDevice         = nullptr;  // VkDevice
    void*    nativePhysicalDevice = nullptr;  // VkPhysicalDevice
    void*    nativeQueue          = nullptr;  // VkQueue (graphics + present)
    uint32_t queueFamilyIndex     = 0;
};

struct SwapChainDesc
{
    void*    nativeSurface = nullptr;  // VkSurfaceKHR
    uint32_t width         = 0;
    uint32_t height        = 0;
};

class IDevice : public IResource
{
public:
    virtual CommandListHandle CreateCommandList()                        = 0;
    virtual FenceHandle       CreateFence()                              = 0;
    virtual SwapChainHandle   CreateSwapChain(const SwapChainDesc& desc) = 0;

    virtual TextureHandle CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage, TextureLayout initialLayout) = 0;

    virtual uint64_t Submit(const CommandListHandle& commandList) = 0;

    virtual void WaitForFence(const FenceHandle& fence, uint64_t value) = 0;

    virtual void WaitForIdle() = 0;
};

class ICommandList : public IResource
{
public:
    virtual void Open()  = 0;
    virtual void Close() = 0;

    virtual void ClearColorTexture(const TextureHandle& texture, const Color& clearValue) = 0;

    virtual void TransitionTextureLayout(const TextureHandle& texture, TextureLayout oldLayout, TextureLayout newLayout) = 0;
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

struct Frame
{
    TextureHandle texture;
    TextureLayout layout     = TextureLayout::eUndefined;
    uint32_t      imageIndex = 0;
};

class ISwapChain : public IResource
{
public:
    virtual bool Acquire(Frame& outFrame)                = 0;
    virtual bool Present(const Frame& frame)             = 0;
    virtual bool Resize(uint32_t width, uint32_t height) = 0;

    virtual uint32_t GetImageCount() const = 0;
};

}  // namespace spark::rhi
