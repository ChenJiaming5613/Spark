#pragma once
#include "texture_data.h"
namespace spark::scene {
class TextureStorage
{
public:
    [[nodiscard]] TextureID          AddTexture(TextureData&& data);
    [[nodiscard]] const TextureData* GetTexture(TextureID id) const;
    [[nodiscard]] uint32_t           GetTextureCount() const;
    void                             ReleaseCpuData();

private:
    friend class ResourceAppend;
    std::vector<TextureData> m_textures;
};
}  // namespace spark::scene
