#include "buffer.h"
#include "vma.h"
#include "utils/log.h"

namespace spark::rhi {

Buffer::Buffer(Device& device, VmaAllocator_T* allocator, VkBuffer buffer, VmaAllocation_T* allocation, const BufferDesc& bufferDesc)
    : m_device(&device)
    , m_allocator(allocator)
    , m_buffer(buffer)
    , m_allocation(allocation)
    , m_size(bufferDesc.size)
    , m_usage(bufferDesc.usage)
    , m_memoryType(bufferDesc.memoryType)
{
}

Buffer::~Buffer()
{
    if(m_buffer != VK_NULL_HANDLE && m_allocation != nullptr)
    {
        vmaDestroyBuffer(m_allocator, m_buffer, m_allocation);
    }
}

bool Buffer::WriteHostData(VkDeviceSize offset, std::span<const std::byte> data) const
{
    if(m_memoryType != BufferMemoryType::HostVisible || m_buffer == VK_NULL_HANDLE || m_allocation == nullptr
       || data.empty() || offset > m_size || data.size() > m_size - offset)
    {
        SPARK_LOG_ERROR("Invalid host buffer write.");
        return false;
    }

    if(vmaCopyMemoryToAllocation(m_allocator, data.data(), m_allocation, offset, data.size()) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaCopyMemoryToAllocation failed.");
        return false;
    }

    return true;
}

}  // namespace spark::rhi
