#include "material_storage.h"
#include <cmath>
#include <utility>

namespace spark::scene {

MaterialID MaterialStorage::AddMaterial(MaterialData&& data)
{
    if(m_materials.size() >= InvalidIndex)
        return {};
    for(int i = 0; i < 4; ++i)
        if(!std::isfinite(data.baseColorFactor[i]))
            return {};
    const MaterialID id{GetMaterialCount()};
    m_materials.push_back(std::move(data));
    return id;
}

const MaterialData* MaterialStorage::GetMaterial(MaterialID id) const
{
    return id.index < m_materials.size() ? &m_materials[id.index] : nullptr;
}

uint32_t MaterialStorage::GetMaterialCount() const
{
    return static_cast<uint32_t>(m_materials.size());
}

}  // namespace spark::scene
