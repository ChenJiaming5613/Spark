#pragma once

#include <cstddef>
#include <source_location>
#include <string_view>

namespace spark::rhi {

class CommandBuffer;
class Device;

// Stack-scoped RAII GPU timing zone for Vulkan command buffers.
// No-op when Tracy is disabled or GPU timestamps are unsupported on the device.
class GpuZoneScope
{
public:
    GpuZoneScope(Device&              device,
                 CommandBuffer&       cmd,
                 std::string_view     name,
                 std::source_location location = std::source_location::current());
    ~GpuZoneScope();

    GpuZoneScope(const GpuZoneScope&)            = delete;
    GpuZoneScope& operator=(const GpuZoneScope&) = delete;
    GpuZoneScope(GpuZoneScope&&)                 = delete;
    GpuZoneScope& operator=(GpuZoneScope&&)      = delete;

private:
    static constexpr std::size_t kStorageSize  = 48;
    static constexpr std::size_t kStorageAlign = 8;

    alignas(kStorageAlign) std::byte m_storage[kStorageSize]{};
    bool                             m_active = false;
};

}  // namespace spark::rhi
