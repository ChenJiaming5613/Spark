#pragma once

#include "resource_data.h"

namespace spark::scene {

// Append-only. IDs belong to one Scene. A pointer returned by Get may be
// invalidated by subsequent additions of the same resource type.
class ResourceStorage
{
public:
    ResourceStorage()                                  = default;
    ResourceStorage(const ResourceStorage&)            = delete;
    ResourceStorage& operator=(const ResourceStorage&) = delete;

    [[nodiscard]] GeometryID          AddGeometry(GeometryData&& data);
    [[nodiscard]] const GeometryData* GetGeometry(GeometryID id) const;
    [[nodiscard]] uint32_t            GetGeometryCount() const;

    [[nodiscard]] MeshID          AddMesh(MeshData&& data);
    [[nodiscard]] const MeshData* GetMesh(MeshID id) const;
    [[nodiscard]] uint32_t        GetMeshCount() const;

    [[nodiscard]] MaterialID          AddMaterial(MaterialData&& data);
    [[nodiscard]] const MaterialData* GetMaterial(MaterialID id) const;
    [[nodiscard]] uint32_t            GetMaterialCount() const;

    [[nodiscard]] TextureID          AddTexture(TextureData&& data);
    [[nodiscard]] const TextureData* GetTexture(TextureID id) const;
    [[nodiscard]] uint32_t           GetTextureCount() const;

    [[nodiscard]] SamplerID          AddSampler(SamplerData&& data);
    [[nodiscard]] const SamplerData* GetSampler(SamplerID id) const;
    [[nodiscard]] uint32_t           GetSamplerCount() const;

    // Retain IDs, counts, mesh ranges, bounds and image dimensions.
    void ReleaseCpuData();

private:
    std::vector<GeometryData> m_geometries;
    std::vector<MeshData>     m_meshes;
    std::vector<MaterialData> m_materials;
    std::vector<TextureData>  m_textures;
    std::vector<SamplerData>  m_samplers;
};

}  // namespace spark::scene
