#pragma once

#include <flecs.h>

#include "node.h"

namespace spark::scene {

// Single-threaded. External node handles, entities and queries must be released before the Scene.
class Scene
{
public:
    Scene();
    ~Scene();
    Scene(const Scene&)            = delete;
    Scene& operator=(const Scene&) = delete;
    Scene(Scene&&)                 = delete;
    Scene& operator=(Scene&&)      = delete;

    [[nodiscard]] NodeHandle GetRootNode() const { return m_rootNode; }
    [[nodiscard]] NodeHandle CreateNode();
    [[nodiscard]] NodeHandle CreateNode(Node* parent);

    void                                  UpdateTransforms();
    [[nodiscard]] const TransformStorage& GetTransformStorage() const { return m_transformStorage; }

    [[nodiscard]] flecs::entity       CreateEntity() { return m_world.entity(); }
    [[nodiscard]] flecs::world&       GetWorld() { return m_world; }
    [[nodiscard]] const flecs::world& GetWorld() const { return m_world; }

private:
    friend class Node;
    NodeHandle AllocateNode();

    TransformStorage m_transformStorage;
    NodeHandle       m_rootNode;
    flecs::world     m_world;
};

}  // namespace spark::scene
