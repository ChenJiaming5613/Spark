#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <volk.h>
#include "base/intrusive.h"

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace spark::rhi {

class Device;

enum class BufferMemoryType : uint8_t
{
    HostVisible,
    DeviceLocal,
    Readback,
};

struct BufferCreateInfo
{
    VkDeviceSize       size       = 0;
    VkBufferUsageFlags usage      = 0;
    BufferMemoryType   memoryType = BufferMemoryType::HostVisible;
};

class Buffer : public IntrusivePtrEnabled<Buffer, std::default_delete<Buffer>, MultiThreadCounter>
{
public:
    ~Buffer();

    bool               IsValid() const { return m_buffer != VK_NULL_HANDLE && m_allocation != nullptr; }
    VkBuffer           GetBuffer() const { return m_buffer; }
    VkDeviceSize       GetSize() const { return m_size; }
    VkBufferUsageFlags GetUsage() const { return m_usage; }
    Device*            GetDevice() const { return m_device; }

    bool WriteHostData(VkDeviceSize offset, std::span<const std::byte> data) const;
    bool ReadHostData(VkDeviceSize offset, std::span<std::byte> data) const;

private:
    friend class Device;

    Buffer(Device& device, VmaAllocator_T* allocator, VkBuffer buffer, VmaAllocation_T* allocation, const BufferCreateInfo& bufferCreateInfo);

    Device*            m_device     = nullptr;
    VmaAllocator_T*    m_allocator  = nullptr;
    VkBuffer           m_buffer     = VK_NULL_HANDLE;
    VmaAllocation_T*   m_allocation = nullptr;
    VkDeviceSize       m_size       = 0;
    VkBufferUsageFlags m_usage      = 0;
    BufferMemoryType   m_memoryType = {};
};

using BufferHandle = IntrusivePtr<Buffer>;

}  // namespace spark::rhi
