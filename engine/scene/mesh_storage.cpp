#include "mesh_storage.h"

#include <cmath>
#include <utility>

namespace spark::scene {

bool MeshData::IsValid() const
{
    if(vertices.empty() || vertices.size() > UINT32_MAX || indices.empty() || indices.size() > UINT32_MAX)
        return false;
    for(const auto& vertex : vertices)
        for(int i = 0; i < 3; ++i)
            if(!std::isfinite(vertex.position[i]) || !std::isfinite(vertex.normal[i]))
                return false;

    auto valid = [&](const SubMesh& s) {
        if((!materials.empty() && s.materialSlot >= materials.size()) || !s.indexCount || s.indexCount % 3
           || s.firstIndex > indices.size() || s.indexCount > indices.size() - s.firstIndex)
            return false;
        for(uint32_t i = 0; i < s.indexCount; ++i)
        {
            const int64_t v = int64_t(indices[s.firstIndex + i]) + s.vertexOffset;
            if(v < 0 || v >= int64_t(vertices.size()))
                return false;
        }
        return true;
    };
    if(subMeshes.empty())
        return valid({0, static_cast<uint32_t>(indices.size())});
    for(const auto& segment : subMeshes)
        if(!valid(segment))
            return false;
    return true;
}

MeshID MeshStorage::AddMesh(MeshData data)
{
    const auto index = GetMeshCount();
    if(index == InvalidIndex || !data.IsValid())
        return {};
    data.vertexCount = static_cast<uint32_t>(data.vertices.size());
    data.indexCount  = static_cast<uint32_t>(data.indices.size());
    m_meshes.push_back(std::move(data));
    return {index};
}

void MeshStorage::ReleaseCpuData()
{
    for(auto& mesh : m_meshes)
    {
        std::vector<Vertex>{}.swap(mesh.vertices);
        std::vector<uint32_t>{}.swap(mesh.indices);
    }
}
}  // namespace spark::scene
