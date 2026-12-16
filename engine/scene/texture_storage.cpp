#include "texture_storage.h"
#include <utility>

namespace spark::scene {

bool TextureData::IsValid() const
{
    if(!width || !height || width > SIZE_MAX / 4 / height || pixels.size() != size_t(width) * height * 4)
        return false;
    return true;
}

TextureID TextureStorage::AddTexture(TextureData&& data)
{
    if(m_textures.size() >= InvalidIndex || !data.IsValid())
        return {};
    const TextureID id{GetTextureCount()};
    m_textures.push_back(std::move(data));
    return id;
}

const TextureData* TextureStorage::GetTexture(TextureID id) const
{
    return id.index < m_textures.size() ? &m_textures[id.index] : nullptr;
}

uint32_t TextureStorage::GetTextureCount() const
{
    return static_cast<uint32_t>(m_textures.size());
}

void TextureStorage::ReleaseCpuData()
{
    for(auto& t : m_textures)
        std::vector<uint8_t>{}.swap(t.pixels);
}
}  // namespace spark::scene
