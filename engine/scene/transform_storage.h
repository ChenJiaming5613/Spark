#pragma once

#include <cstdint>
#include <vector>

#include "transform.h"

namespace spark::scene {

using TransformIndex                                  = uint32_t;
inline constexpr TransformIndex InvalidTransformIndex = UINT32_MAX;

class TransformStorage
{
public:
    ~TransformStorage();

    [[nodiscard]] TransformIndex Allocate();
    void                         Free(TransformIndex index);

    [[nodiscard]] Transform&       GetTransform(TransformIndex index);
    [[nodiscard]] const Transform& GetTransform(TransformIndex index) const;
    [[nodiscard]] glm::mat4&       GetWorldTransform(TransformIndex index);
    [[nodiscard]] const glm::mat4& GetWorldTransform(TransformIndex index) const;

    [[nodiscard]] uint32_t GetSlotCount() const;
    [[nodiscard]] uint32_t GetActiveCount() const;
    [[nodiscard]] bool     IsAllocated(TransformIndex index) const;

private:
    std::vector<Transform>      m_transforms;
    std::vector<glm::mat4>      m_worldTransforms;
    std::vector<TransformIndex> m_freeIndices;
    std::vector<uint8_t>        m_allocated;
};

}  // namespace spark::scene
