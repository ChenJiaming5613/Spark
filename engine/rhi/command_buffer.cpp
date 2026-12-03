#include "command_buffer.h"

namespace spark::rhi {

void CommandBufferDeleter::operator()(CommandBuffer* cmd) {}

}  // namespace spark::rhi