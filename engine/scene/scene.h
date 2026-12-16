#pragma once

#include <flecs.h>

#include "mesh_storage.h"
#include "material_storage.h"
#include "texture_storage.h"
#include "scene_components.h"

namespace spark::scene {

// Entity and query handles borrow this world. Perform structural edits outside traversal.
class Scene
{
public:
    Scene();
    ~Scene()                       = default;
    Scene(const Scene&)            = delete;
    Scene& operator=(const Scene&) = delete;

    [[nodiscard]] flecs::entity GetRoot() const { return m_root; }
    [[nodiscard]] flecs::entity CreateEntity() { return CreateEntity(m_root); }
    [[nodiscard]] flecs::entity CreateEntity(flecs::entity parent);
    // Copies local transforms and mesh references under the root.
    [[nodiscard]] flecs::entity CloneEntity(flecs::entity source, bool recursive = true);
    [[nodiscard]] bool          DestroyEntity(flecs::entity entity);
    [[nodiscard]] bool          SetParent(flecs::entity entity, flecs::entity parent);
    void                        UpdateTransforms();

    [[nodiscard]] flecs::world&          GetWorld() { return m_world; }
    [[nodiscard]] const flecs::world&    GetWorld() const { return m_world; }
    [[nodiscard]] MeshStorage&           GetMeshStorage() { return m_meshStorage; }
    [[nodiscard]] const MeshStorage&     GetMeshStorage() const { return m_meshStorage; }
    [[nodiscard]] MaterialStorage&       GetMaterialStorage() { return m_materialStorage; }
    [[nodiscard]] const MaterialStorage& GetMaterialStorage() const { return m_materialStorage; }
    [[nodiscard]] TextureStorage&        GetTextureStorage() { return m_textureStorage; }
    [[nodiscard]] const TextureStorage&  GetTextureStorage() const { return m_textureStorage; }
    void                                 ReleaseCpuData();

private:
    bool          IsNode(flecs::entity e) const;
    bool          ValidPath(flecs::entity parent, flecs::entity_t excluded = 0) const;
    void          Attach(flecs::entity node, flecs::entity parent);
    flecs::entity Append(flecs::entity parent, const TransformComponent& local);

    MeshStorage     m_meshStorage;
    MaterialStorage m_materialStorage;
    TextureStorage  m_textureStorage;
    flecs::world    m_world;
    flecs::entity   m_root;

    flecs::query<const TransformComponent, const WorldTransformComponent*, WorldTransformComponent> m_transformQuery;
};
}  // namespace spark::scene
