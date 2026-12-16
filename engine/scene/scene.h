#pragma once

#include <flecs.h>

#include "mesh_storage.h"
#include "prefab.h"
#include "scene_components.h"

namespace spark::scene {

// Entity and query handles borrow this world. Perform structural edits outside traversal.
class Scene
{
public:
    Scene();
    explicit Scene(const MeshStorage& storage);
    ~Scene()                       = default;
    Scene(const Scene&)            = delete;
    Scene& operator=(const Scene&) = delete;

    [[nodiscard]] flecs::entity GetRoot() const { return m_root; }
    [[nodiscard]] flecs::entity CreateEntity() { return m_world.entity(); }
    [[nodiscard]] flecs::entity CreateNode() { return CreateNode(m_root); }
    [[nodiscard]] flecs::entity CreateNode(flecs::entity parent);
    [[nodiscard]] flecs::entity Instantiate(const Prefab& prefab) { return Instantiate(prefab, m_root); }
    [[nodiscard]] flecs::entity Instantiate(const Prefab& prefab, flecs::entity parent);
    // Preserves local TRS. World matrices are refreshed by UpdateTransforms.
    [[nodiscard]] bool SetParent(flecs::entity node, flecs::entity parent);
    [[nodiscard]] bool DestroyNode(flecs::entity node);
    void               UpdateTransforms();

    [[nodiscard]] flecs::world&       GetWorld() { return m_world; }
    [[nodiscard]] const flecs::world& GetWorld() const { return m_world; }
    [[nodiscard]] const MeshStorage*  GetMeshStorage() const { return m_storage; }
    [[nodiscard]] const auto&         GetMeshQuery() const { return m_meshQuery; }

private:
    bool          IsNode(flecs::entity e) const;
    bool          ValidPath(flecs::entity parent, flecs::entity_t excluded = 0) const;
    void          Attach(flecs::entity node, flecs::entity parent);
    flecs::entity Append(flecs::entity parent, const TransformComponent& local);

    const MeshStorage* m_storage = nullptr;
    flecs::world       m_world;
    flecs::entity      m_root;

    flecs::query<const TransformComponent, const WorldTransformComponent*, WorldTransformComponent> m_transformQuery;
    flecs::query<const WorldTransformComponent, const MeshComponent>                                m_meshQuery;
};

}  // namespace spark::scene
