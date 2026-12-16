#pragma once

#include "mesh_data.h"

namespace spark::scene {

// IDs are local to this storage. References are invalidated by growth.
class MeshStorage
{
public:
    MeshStorage()                              = default;
    MeshStorage(const MeshStorage&)            = delete;
    MeshStorage& operator=(const MeshStorage&) = delete;

    [[nodiscard]] MeshID          AddMesh(MeshData data);
    [[nodiscard]] bool            IsValid(MeshID id) const { return id.index < m_meshes.size(); }
    [[nodiscard]] const MeshData& GetMesh(MeshID id) const { return m_meshes.at(id.index); }
    [[nodiscard]] uint32_t        GetMeshCount() const { return static_cast<uint32_t>(m_meshes.size()); }

    void ReleaseCpuData();

private:
    friend class ResourceAppend;
    static bool           Validate(const MeshData& data);
    std::vector<MeshData> m_meshes;
};

}  // namespace spark::scene
