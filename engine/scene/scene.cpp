#include "scene.h"
#include <optional>
#include "scene_components.h"

#include <cassert>

namespace spark::scene {

Scene::Scene()
    : m_rootEntity(m_world.entity().set(TransformComponent{}).set(WorldTransformComponent{}))
    , m_transformQuery(
          m_world.query_builder<const TransformComponent, const WorldTransformComponent*, WorldTransformComponent>()
              .term_at(1)
              .parent()
              .cascade()
              .build())
{
}

bool Scene::IsNode(flecs::entity e) const
{
    return e.world().c_ptr() == m_world.c_ptr() && e.is_alive() && e.has<TransformComponent>()
           && e.has<WorldTransformComponent>();
}

bool Scene::ValidPath(flecs::entity parent, flecs::entity_t excluded) const
{
    // Also terminate if a caller bypassed Scene and introduced a cycle.
    auto slow = parent;
    for(bool advance = false; IsNode(parent) && parent.id() != excluded; advance = !advance)
    {
        if(parent == m_rootEntity)
            return true;
        parent = parent.parent();
        if(advance)
            slow = slow.parent();
        if(slow == parent)
            return false;
    }
    return false;
}

void Scene::Attach(flecs::entity node, flecs::entity parent)
{
    if(parent == m_rootEntity)
        node.child_of(parent);
    else
        node.set(flecs::Parent{parent});
}

flecs::entity Scene::Append(flecs::entity parent, const TransformComponent& local)
{
    auto node = m_world.entity().set(local).set(WorldTransformComponent{});
    Attach(node, parent);
    return node;
}

flecs::entity Scene::CreateEntity(flecs::entity parent)
{
    if(!ValidPath(parent))
        return {};
    return Append(parent, {});
}

bool Scene::SetParent(flecs::entity node, flecs::entity parent)
{
    if(!IsNode(node) || node == m_rootEntity || !ValidPath(parent, node.id()))
        return false;
    if(node.parent() != parent)
        Attach(node, parent);
    return true;
}

bool Scene::DestroyEntity(flecs::entity node)
{
    if(!IsNode(node) || node == m_rootEntity)
        return false;
    node.destruct();
    return true;
}

flecs::entity Scene::CloneEntity(flecs::entity source, bool recursive)
{
    if(source == m_rootEntity || !ValidPath(source))
        return {};
    // Gather first. Creating entities during children() would invalidate the Flecs iterator.
    struct Copy
    {
        flecs::entity                            original;
        size_t                                   parent;
        TransformComponent                       local;
        StaticMeshComponent                      mesh;
        bool                                     hasMesh;
        std::optional<DirectionalLightComponent> light;
    };
    std::vector<Copy> snapshot;
    auto              collect = [&](flecs::entity e, size_t parent) {
        if(!IsNode(e))
            return false;
        auto*       mesh  = e.try_get<StaticMeshComponent>();
        const auto* light = e.try_get<DirectionalLightComponent>();
        snapshot.push_back({e, parent, e.get<TransformComponent>(), mesh ? *mesh : StaticMeshComponent{},
                            mesh != nullptr, light ? std::optional{*light} : std::nullopt});
        return true;
    };
    if(!collect(source, 0))
        return {};
    for(size_t i = 0; recursive && i < snapshot.size(); ++i)
    {
        auto e     = snapshot[i].original;
        bool valid = true;
        e.children([&](flecs::entity child) {
            if(!collect(child, i))
                valid = false;
        });
        if(!valid)
            return {};
    }
    std::vector<flecs::entity> copies;
    copies.reserve(snapshot.size());
    for(const auto& item : snapshot)
    {
        auto e = Append(copies.empty() ? m_rootEntity : copies[item.parent], item.local);
        if(!e)
        {
            if(!copies.empty())
                (void)DestroyEntity(copies.front());
            return {};
        }
        if(item.hasMesh)
            e.set(item.mesh);
        if(item.light)
            e.set(*item.light);
        copies.push_back(e);
    }
    return copies.front();
}

void Scene::ReleaseCpuData()
{
    m_resourceStorage.ReleaseCpuData();
}

void Scene::UpdateTransforms()
{
    m_transformQuery.each([this](flecs::entity e, const TransformComponent& local,
                                 const WorldTransformComponent* parent, WorldTransformComponent& world) {
        assert((e == m_rootEntity) == (parent == nullptr));
        world.matrix = parent ? parent->matrix * CalcTRSMatrix(local) : CalcTRSMatrix(local);
    });
}

}  // namespace spark::scene
