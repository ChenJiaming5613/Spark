#include "semaphore.h"

namespace spark::rhi {

void SemaphoreDeleter::operator()(Semaphore* semaphore) {}

Semaphore::~Semaphore() {}

}  // namespace spark::rhi