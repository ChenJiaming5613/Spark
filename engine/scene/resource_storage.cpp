#include "resource_storage.h"

#include <algorithm>
#include <cmath>
#include "math/math.h"
#include <utility>

namespace spark::scene {

bool GeometryData::IsValid() const
{
    if(positions.empty() || positions.size() > UINT32_MAX || indices.empty() || indices.size() > UINT32_MAX)
        return false;

    const size_t count = positions.size();
    if((!normals.empty() && normals.size() != count) || (!tangents.empty() && tangents.size() != count)
       || (!texCoords.empty() && texCoords.size() != count) || (!colors.empty() && colors.size() != count))
        return false;

    const auto isFinite4 = [](const math::vec4& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
    };
    for(const auto& p : positions)
        if(!math::IsFinite(p))
            return false;
    for(const auto& n : normals)
        if(!math::IsFinite(n))
            return false;
    for(const auto& t : tangents)
        if(!isFinite4(t))
            return false;
    for(const auto& uv : texCoords)
        if(!math::IsFinite(uv))
            return false;
    for(const auto& c : colors)
        if(!isFinite4(c))
            return false;

    return true;
}

namespace {
bool CheckRange(const MeshData& mesh, const GeometryData& source, AABB* bounds)
{
    if(!mesh.indexCount || mesh.indexCount % 3 || mesh.firstIndex > source.indices.size()
       || mesh.indexCount > source.indices.size() - mesh.firstIndex)
        return false;

    for(uint32_t i = 0; i < mesh.indexCount; ++i)
    {
        const int64_t vertex = int64_t(source.indices[size_t(mesh.firstIndex) + i]) + mesh.vertexOffset;
        if(vertex < 0 || uint64_t(vertex) >= source.positions.size())
            return false;
        if(bounds)
        {
            const auto& p = source.positions[size_t(vertex)];
            bounds->min   = i ? math::min(bounds->min, p) : p;
            bounds->max   = i ? math::max(bounds->max, p) : p;
        }
    }
    return true;
}
}  // namespace

bool MeshData::IsValid(const GeometryData& source) const
{
    return CheckRange(*this, source, nullptr);
}

GeometryID ResourceStorage::AddGeometry(GeometryData&& data)
{
    if(m_geometries.size() >= InvalidIndex || !data.IsValid())
        return {};
    const GeometryID id{GetGeometryCount()};
    data.vertexCount = static_cast<uint32_t>(data.positions.size());
    data.indexCount  = static_cast<uint32_t>(data.indices.size());
    m_geometries.push_back(std::move(data));
    return id;
}

const GeometryData* ResourceStorage::GetGeometry(GeometryID id) const
{
    return id.index < m_geometries.size() ? &m_geometries[id.index] : nullptr;
}

uint32_t ResourceStorage::GetGeometryCount() const
{
    return static_cast<uint32_t>(m_geometries.size());
}

MeshID ResourceStorage::AddMesh(MeshData&& data)
{
    const auto* geometry = GetGeometry(data.geometry);
    if(!geometry || m_meshes.size() >= InvalidIndex || !CheckRange(data, *geometry, &data.bounds))
        return {};
    const MeshID id{GetMeshCount()};
    m_meshes.push_back(std::move(data));
    return id;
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
    const auto unit        = [](float v) { return v >= 0.F && v <= 1.F; };
    const auto nonNegative = [](float v) { return std::isfinite(v) && v >= 0.F; };
    const bool validAlpha = alphaMode == AlphaMode::Opaque || alphaMode == AlphaMode::Mask || alphaMode == AlphaMode::Blend;
    if(!validAlpha || !unit(alphaCutoff))
        return false;
    for(int i = 0; i < 4; ++i)
        if(!unit(baseColorFactor[i]) || (i < 3 && !nonNegative(emissiveFactor[i])))
            return false;
    return unit(metallicFactor) && unit(roughnessFactor) && unit(occlusionStrength) && std::isfinite(normalScale);
}

MaterialID ResourceStorage::AddMaterial(MaterialData&& data)
{
    if(m_materials.size() >= InvalidIndex || !data.IsValid())
        return {};
    for(size_t i = 0; i < MaterialData::textures.size(); ++i)
    {
        const auto  texId   = data.*MaterialData::textures[i];
        const auto* texture = GetTexture(texId);
        if(texId.IsValid() && (!texture || texture->colorSpace != MaterialData::textureColorSpaces[i]))
            return {};

        const auto samplerId = data.*MaterialData::samplers[i];
        if(samplerId.IsValid() && (!texId.IsValid() || !GetSampler(samplerId)))
            return {};
    }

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

bool SamplerData::IsValid() const
{
    const bool validMag  = magFilter == TextureFilter::Nearest || magFilter == TextureFilter::Linear;
    const bool validMin  = minFilter == TextureFilter::Nearest || minFilter == TextureFilter::Linear;
    const bool validMip  = mipmapMode == TextureMipmapMode::None || mipmapMode == TextureMipmapMode::Nearest
                           || mipmapMode == TextureMipmapMode::Linear;
    const auto validWrap = [](TextureWrapMode mode) {
        return mode == TextureWrapMode::Repeat || mode == TextureWrapMode::MirroredRepeat || mode == TextureWrapMode::ClampToEdge;
    };
    return validMag && validMin && validMip && validWrap(wrapU) && validWrap(wrapV);
}

bool IsCompressedTextureFormat(TextureFormat format)
{
    switch(format)
    {
        case TextureFormat::BC1:
        case TextureFormat::BC3:
        case TextureFormat::BC4:
        case TextureFormat::BC5:
        case TextureFormat::BC7:
            return true;
        case TextureFormat::RGBA8:
        default:
            return false;
    }
}

namespace {
struct TextureFormatLayout
{
    uint32_t blockWidth  = 0;
    uint32_t blockHeight = 0;
    uint32_t blockBytes  = 0;
};

TextureFormatLayout GetTextureFormatLayout(TextureFormat format)
{
    switch(format)
    {
        case TextureFormat::RGBA8:
            return {1U, 1U, 4U};
        case TextureFormat::BC1:
        case TextureFormat::BC4:
            return {4U, 4U, 8U};
        case TextureFormat::BC3:
        case TextureFormat::BC5:
        case TextureFormat::BC7:
            return {4U, 4U, 16U};
        default:
            return {};
    }
}
}  // namespace

uint32_t CalcMaxTextureMipLevels(uint32_t width, uint32_t height)
{
    if(width == 0U || height == 0U)
        return 0U;
    uint32_t levels = 1U;
    uint32_t extent = width > height ? width : height;
    while(extent > 1U)
    {
        extent >>= 1U;
        ++levels;
    }
    return levels;
}

size_t CalcTextureMipByteSize(uint32_t width, uint32_t height, uint32_t mipLevel, TextureFormat format)
{
    const auto layout = GetTextureFormatLayout(format);
    if(width == 0U || height == 0U || layout.blockBytes == 0U)
        return 0U;
    const uint32_t mipW    = mipLevel >= 32U ? 1U : std::max(1U, width >> mipLevel);
    const uint32_t mipH    = mipLevel >= 32U ? 1U : std::max(1U, height >> mipLevel);
    const uint64_t blocksX = (uint64_t(mipW) + layout.blockWidth - 1U) / layout.blockWidth;
    const uint64_t blocksY = (uint64_t(mipH) + layout.blockHeight - 1U) / layout.blockHeight;
    if(blocksX > SIZE_MAX / layout.blockBytes || blocksY > SIZE_MAX / (blocksX * layout.blockBytes))
        return 0U;
    return size_t(blocksX * blocksY * layout.blockBytes);
}

size_t CalcTextureTotalByteSize(uint32_t width, uint32_t height, uint32_t mipLevels, TextureFormat format)
{
    const uint32_t maxMips = CalcMaxTextureMipLevels(width, height);
    if(mipLevels == 0U || mipLevels > maxMips)
        return 0U;
    size_t total = 0U;
    for(uint32_t level = 0U; level < mipLevels; ++level)
    {
        const size_t levelBytes = CalcTextureMipByteSize(width, height, level, format);
        if(levelBytes == 0U || levelBytes > SIZE_MAX - total)
            return 0U;
        total += levelBytes;
    }
    return total;
}

bool TextureData::IsValid() const
{
    if(colorSpace != TextureColorSpace::Linear && colorSpace != TextureColorSpace::SRGB)
        return false;
    if((format == TextureFormat::BC4 || format == TextureFormat::BC5) && colorSpace == TextureColorSpace::SRGB)
        return false;
    const size_t expectedBytes = CalcTextureTotalByteSize(width, height, mipLevels, format);
    return expectedBytes != 0U && pixels.size() == expectedBytes;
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

SamplerID ResourceStorage::AddSampler(SamplerData&& data)
{
    if(m_samplers.size() >= InvalidIndex || !data.IsValid())
        return {};
    const SamplerID id{GetSamplerCount()};
    m_samplers.push_back(std::move(data));
    return id;
}

const SamplerData* ResourceStorage::GetSampler(SamplerID id) const
{
    return id.index < m_samplers.size() ? &m_samplers[id.index] : nullptr;
}

uint32_t ResourceStorage::GetSamplerCount() const
{
    return static_cast<uint32_t>(m_samplers.size());
}

void ResourceStorage::ReleaseCpuData()
{
    for(auto& geometry : m_geometries)
    {
        std::vector<math::vec3>{}.swap(geometry.positions);
        std::vector<math::vec3>{}.swap(geometry.normals);
        std::vector<math::vec4>{}.swap(geometry.tangents);
        std::vector<math::vec2>{}.swap(geometry.texCoords);
        std::vector<math::vec4>{}.swap(geometry.colors);
        std::vector<uint32_t>{}.swap(geometry.indices);
    }
    for(auto& t : m_textures)
        std::vector<uint8_t>{}.swap(t.pixels);
}

}  // namespace spark::scene
