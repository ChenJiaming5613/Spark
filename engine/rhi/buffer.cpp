#include "buffer.h"
#include "vma.h"

namespace spark::rhi {

Buffer::Buffer(VmaAllocator_T* allocator, VkBuffer buffer, VmaAllocation_T* allocation, VkDeviceSize size)
    : m_allocator(allocator)
    , m_buffer(buffer)
    , m_allocation(allocation)
    , m_size(size)
{
}

Buffer::~Buffer()
{
    if(m_buffer != VK_NULL_HANDLE && m_allocation != nullptr)
        vmaDestroyBuffer(m_allocator, m_buffer, m_allocation);
}

}  // namespace spark::rhi
