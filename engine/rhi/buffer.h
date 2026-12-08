#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <volk.h>
#include "utils/intrusive.h"

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace spark::rhi {

enum class BufferMemoryType : uint8_t
{
    HostVisible,
    DeviceLocal,
};

struct BufferInfo
{
    VkDeviceSize       size       = 0;
    VkBufferUsageFlags usage      = 0;
    BufferMemoryType   memoryType = BufferMemoryType::HostVisible;
};

class Buffer : public IntrusivePtrEnabled<Buffer, std::default_delete<Buffer>, MultiThreadCounter>
{
public:
    ~Buffer();

    bool         IsValid() const { return m_buffer != VK_NULL_HANDLE && m_allocation != nullptr; }
    VkBuffer     GetBuffer() const { return m_buffer; }
    VkDeviceSize GetSize() const { return m_size; }

    bool WriteHostData(VkDeviceSize offset, std::span<const std::byte> data);

private:
    friend class Device;

    Buffer(VmaAllocator_T* allocator, VkBuffer buffer, VmaAllocation_T* allocation, VkDeviceSize size, bool hostVisible);

    VmaAllocator_T*  m_allocator   = nullptr;
    VkBuffer         m_buffer      = VK_NULL_HANDLE;
    VmaAllocation_T* m_allocation  = nullptr;
    VkDeviceSize     m_size        = 0;
    bool             m_hostVisible = false;
};

using BufferHandle = IntrusivePtr<Buffer>;

}  // namespace spark::rhi
