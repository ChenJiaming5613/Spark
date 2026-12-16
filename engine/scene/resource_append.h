#pragma once
#include "scene.h"

namespace spark::scene {
// Internal append transaction. The caller performs no other mutations during publication.
class ResourceAppend
{
public:
    explicit ResourceAppend(Scene& scene)
        : m_scene(scene)
        , m_meshes(scene.GetMeshStorage().GetMeshCount())
        , m_materials(scene.GetMaterialStorage().GetMaterialCount())
        , m_textures(scene.GetTextureStorage().GetTextureCount())
    {
    }
    ResourceAppend(const ResourceAppend&)            = delete;
    ResourceAppend& operator=(const ResourceAppend&) = delete;
    ~ResourceAppend()
    {
        if(m_committed)
            return;
        if(m_root)
            (void)m_scene.DestroyEntity(m_root);
        m_scene.GetMeshStorage().m_meshes.resize(m_meshes);
        m_scene.GetMaterialStorage().m_materials.resize(m_materials);
        m_scene.GetTextureStorage().m_textures.resize(m_textures);
    }
    flecs::entity CreateRoot() { return m_root = m_scene.CreateEntity(); }
    void          Commit() { m_committed = true; }

private:
    Scene&        m_scene;
    uint32_t      m_meshes, m_materials, m_textures;
    flecs::entity m_root;
    bool          m_committed = false;
};
}  // namespace spark::scene
