#include "mesh_storage.h"

#include <cmath>
#include <utility>

namespace spark::scene {

bool MeshStorage::Validate(const MeshData& data)
{
    if(data.vertices.empty() || data.vertices.size() > UINT32_MAX || data.indices.empty() || data.indices.size() > UINT32_MAX)
        return false;
    for(const auto& vertex : data.vertices)
        for(int i = 0; i < 3; ++i)
            if(!std::isfinite(vertex.position[i]) || !std::isfinite(vertex.normal[i]))
                return false;

    auto valid = [&](const SubMesh& s) {
        if((!data.materials.empty() && s.materialSlot >= data.materials.size()) || !s.indexCount || s.indexCount % 3
           || s.firstIndex > data.indices.size() || s.indexCount > data.indices.size() - s.firstIndex)
            return false;
        for(uint32_t i = 0; i < s.indexCount; ++i)
        {
            const int64_t v = int64_t(data.indices[s.firstIndex + i]) + s.vertexOffset;
            if(v < 0 || v >= int64_t(data.vertices.size()))
                return false;
        }
        return true;
    };
    if(data.subMeshes.empty())
        return valid({0, static_cast<uint32_t>(data.indices.size())});
    for(const auto& segment : data.subMeshes)
        if(!valid(segment))
            return false;
    return true;
}

MeshID MeshStorage::AddMesh(MeshData data)
{
    const auto index = GetMeshCount();
    if(index == InvalidIndex || !Validate(data))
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
