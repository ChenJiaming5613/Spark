#include "resource_storage.h"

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

MeshID ResourceStorage::AddMesh(MeshData&& data)
{
    const auto index = GetMeshCount();
    if(index == InvalidIndex || !data.IsValid())
        return {};
    for(const auto id : data.materials)
        if(id.IsValid() && !GetMaterial(id))
            return {};

    data.vertexCount = static_cast<uint32_t>(data.vertices.size());
    data.indexCount  = static_cast<uint32_t>(data.indices.size());
    m_meshes.push_back(std::move(data));
    return {index};
}

const MeshData* ResourceStorage::GetMesh(MeshID id) const
{
    return id.index < m_meshes.size() ? &m_meshes[id.index] : nullptr;
}

uint32_t ResourceStorage::GetMeshCount() const
{
    return static_cast<uint32_t>(m_meshes.size());
}

bool MaterialData::IsValid() const
{
    for(int i = 0; i < 4; ++i)
        if(!std::isfinite(baseColorFactor[i]))
            return false;
    return true;
}

MaterialID ResourceStorage::AddMaterial(MaterialData&& data)
{
    if(m_materials.size() >= InvalidIndex || !data.IsValid())
        return {};
    if(data.baseColorTexture.IsValid() && !GetTexture(data.baseColorTexture))
        return {};

    const MaterialID id{GetMaterialCount()};
    m_materials.push_back(std::move(data));
    return id;
}

const MaterialData* ResourceStorage::GetMaterial(MaterialID id) const
{
    return id.index < m_materials.size() ? &m_materials[id.index] : nullptr;
}

uint32_t ResourceStorage::GetMaterialCount() const
{
    return static_cast<uint32_t>(m_materials.size());
}

bool TextureData::IsValid() const
{
    if(!width || !height || width > SIZE_MAX / 4 / height || pixels.size() != size_t(width) * height * 4)
        return false;
    return true;
}

TextureID ResourceStorage::AddTexture(TextureData&& data)
{
    if(m_textures.size() >= InvalidIndex || !data.IsValid())
        return {};
    const TextureID id{GetTextureCount()};
    m_textures.push_back(std::move(data));
    return id;
}

const TextureData* ResourceStorage::GetTexture(TextureID id) const
{
    return id.index < m_textures.size() ? &m_textures[id.index] : nullptr;
}

uint32_t ResourceStorage::GetTextureCount() const
{
    return static_cast<uint32_t>(m_textures.size());
}

void ResourceStorage::ReleaseCpuData()
{
    for(auto& mesh : m_meshes)
    {
        std::vector<Vertex>{}.swap(mesh.vertices);
        std::vector<uint32_t>{}.swap(mesh.indices);
    }
    for(auto& t : m_textures)
        std::vector<uint8_t>{}.swap(t.pixels);
}

}  // namespace spark::scene
