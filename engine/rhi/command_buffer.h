#pragma once

#include "utils/intrusive.h"

namespace spark::rhi {

class CommandBuffer;
struct CommandBufferDeleter
{
    void operator()(CommandBuffer* cmd);
};

class CommandBuffer : public IntrusivePtrEnabled<CommandBuffer, CommandBufferDeleter, MultiThreadCounter>
{
};

using CommandBufferHandle = IntrusivePtr<CommandBuffer>;

}  // namespace spark::rhi
