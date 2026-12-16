#include "scene.h"

#include <cassert>

namespace spark::scene {

Scene::Scene()
    : m_root(m_world.entity().set(TransformComponent{}).set(WorldTransformComponent{}))
    , m_transformQuery(
          m_world.query_builder<const TransformComponent, const WorldTransformComponent*, WorldTransformComponent>()
              .term_at(1)
              .parent()
              .cascade()
              .build())
    , m_meshQuery(m_world.query_builder<const WorldTransformComponent, const MeshComponent>().cached().build())
{
}

Scene::Scene(const MeshStorage& storage)
    : Scene()
{
    m_storage = &storage;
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
        if(parent == m_root)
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
    if(parent == m_root)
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

flecs::entity Scene::CreateNode(flecs::entity parent)
{
    if(!ValidPath(parent))
        return {};
    return Append(parent, {});
}

bool Scene::SetParent(flecs::entity node, flecs::entity parent)
{
    if(!IsNode(node) || node == m_root || !ValidPath(parent, node.id()))
        return false;
    if(node.parent() != parent)
        Attach(node, parent);
    return true;
}

bool Scene::DestroyNode(flecs::entity node)
{
    if(!IsNode(node) || node == m_root)
        return false;
    node.destruct();
    return true;
}

flecs::entity Scene::Instantiate(const Prefab& prefab, flecs::entity parent)
{
    if(!m_storage || prefab.m_owner != m_storage || !ValidPath(parent))
        return {};
    std::vector<flecs::entity> nodes;
    nodes.reserve(prefab.m_nodes.size());
    const auto root = Append(parent, {});
    // Registration guarantees parent-first order. No parent-chain scan per imported node.
    for(const auto& src : prefab.m_nodes)
    {
        if((src.parent != InvalidIndex && src.parent >= nodes.size())
           || (src.mesh != InvalidIndex && (src.mesh >= prefab.m_meshes.size() || !m_storage->IsValid(prefab.m_meshes[src.mesh]))))
        {
            root.destruct();
            return {};
        }
        auto node = Append(src.parent == InvalidIndex ? root : nodes[src.parent], src.local);
        if(src.mesh != InvalidIndex)
            node.set(MeshComponent{prefab.m_meshes[src.mesh]});
        nodes.push_back(node);
    }
    return root;
}

void Scene::UpdateTransforms()
{
    m_transformQuery.each([this](flecs::entity e, const TransformComponent& local,
                                 const WorldTransformComponent* parent, WorldTransformComponent& world) {
        assert((e == m_root) == (parent == nullptr));
        world.matrix = parent ? parent->matrix * local.ToMatrix() : local.ToMatrix();
    });
}

}  // namespace spark::scene
