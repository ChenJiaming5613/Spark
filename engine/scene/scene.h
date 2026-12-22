#pragma once

#include <flecs.h>
#include <string>
#include <string_view>

#include "resource_storage.h"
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

    [[nodiscard]] flecs::entity GetRootEntity() const { return m_rootEntity; }
    [[nodiscard]] flecs::entity CreateEntity() { return CreateEntity(m_rootEntity); }
    [[nodiscard]] flecs::entity CreateEntity(flecs::entity parent);
    // Copies local transforms and mesh/material references under the root.
    [[nodiscard]] flecs::entity CloneEntity(flecs::entity source, bool recursive = true);
    [[nodiscard]] bool          DestroyEntity(flecs::entity entity);
    [[nodiscard]] bool          SetParent(flecs::entity entity, flecs::entity parent);
    // Assigns a sibling-unique name under entity's parent, appending _<n> on collision.
    // Pass an empty view to clear the entity name.
    [[nodiscard]] bool SetEntityName(flecs::entity entity, std::string_view name);
    void               UpdateTransforms();

    [[nodiscard]] flecs::world&          GetWorld() { return m_world; }
    [[nodiscard]] const flecs::world&    GetWorld() const { return m_world; }
    [[nodiscard]] ResourceStorage&       GetResourceStorage() { return m_resourceStorage; }
    [[nodiscard]] const ResourceStorage& GetResourceStorage() const { return m_resourceStorage; }
    void                                 ReleaseCpuData();

private:
    bool IsNode(flecs::entity e) const;
    bool ValidPath(flecs::entity parent, flecs::entity_t excluded = 0) const;
    std::string MakeUniqueChildName(flecs::entity parent, std::string_view desiredName, flecs::entity_t excluded = 0) const;
    void          Attach(flecs::entity node, flecs::entity parent);
    flecs::entity Append(flecs::entity parent, const TransformComponent& local);

    ResourceStorage m_resourceStorage;
    flecs::world    m_world;
    flecs::entity   m_rootEntity;

    flecs::query<const TransformComponent, const WorldTransformComponent*, WorldTransformComponent> m_transformQuery;
};
}  // namespace spark::scene
