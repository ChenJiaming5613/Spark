#include "transform_storage.h"

#include <algorithm>

#include "base/log.h"

namespace spark::scene {

TransformStorage::~TransformStorage()
{
    SPARK_ASSERT(GetActiveCount() == 0);
}

TransformIndex TransformStorage::Allocate()
{
    if(!m_freeIndices.empty())
    {
        const TransformIndex index = m_freeIndices.back();
        m_freeIndices.pop_back();
        m_transforms[index]      = Transform{};
        m_worldTransforms[index] = glm::mat4(1.f);
        m_allocated[index]       = 1;
        return index;
    }

    const auto index = GetSlotCount();
    if(index == InvalidTransformIndex)
    {
        SPARK_LOG_ERROR("Transform slots exhausted.");
        return InvalidTransformIndex;
    }

    if(index >= std::min({m_transforms.capacity(), m_worldTransforms.capacity(), m_allocated.capacity(), m_freeIndices.capacity()}))
    {
        const auto limit = std::min<size_t>({InvalidTransformIndex, m_transforms.max_size(), m_worldTransforms.max_size(),
                                             m_allocated.max_size(), m_freeIndices.max_size()});
        if(index >= limit)
            return InvalidTransformIndex;

        const size_t capacity = index + std::min(limit - index, std::max<size_t>(1, index));
        m_transforms.reserve(capacity);
        m_worldTransforms.reserve(capacity);
        m_allocated.reserve(capacity);
        m_freeIndices.reserve(capacity);
    }

    m_transforms.emplace_back();
    m_worldTransforms.emplace_back(1.f);
    m_allocated.push_back(1);
    return index;
}

void TransformStorage::Free(TransformIndex index)
{
    if(!IsAllocated(index))
    {
        SPARK_ASSERT(false);
        return;
    }
    m_allocated[index] = 0;
    m_freeIndices.push_back(index);
}

Transform& TransformStorage::GetTransform(TransformIndex index)
{
    SPARK_ASSERT(IsAllocated(index));
    return m_transforms[index];
}

const Transform& TransformStorage::GetTransform(TransformIndex index) const
{
    SPARK_ASSERT(IsAllocated(index));
    return m_transforms[index];
}

glm::mat4& TransformStorage::GetWorldTransform(TransformIndex index)
{
    SPARK_ASSERT(IsAllocated(index));
    return m_worldTransforms[index];
}

const glm::mat4& TransformStorage::GetWorldTransform(TransformIndex index) const
{
    SPARK_ASSERT(IsAllocated(index));
    return m_worldTransforms[index];
}

uint32_t TransformStorage::GetSlotCount() const
{
    return static_cast<uint32_t>(m_allocated.size());
}

uint32_t TransformStorage::GetActiveCount() const
{
    return static_cast<uint32_t>(m_allocated.size() - m_freeIndices.size());
}

bool TransformStorage::IsAllocated(TransformIndex index) const
{
    return index < m_allocated.size() && m_allocated[index] != 0;
}

}  // namespace spark::scene
