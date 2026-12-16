#pragma once
#include "material_data.h"
#include <vector>
namespace spark::scene {
class MaterialStorage
{
public:
    [[nodiscard]] MaterialID          AddMaterial(MaterialData&& data);
    [[nodiscard]] const MaterialData* GetMaterial(MaterialID id) const;
    [[nodiscard]] uint32_t            GetMaterialCount() const;

private:
    friend class ResourceAppend;
    std::vector<MaterialData> m_materials;
};
}  // namespace spark::scene
