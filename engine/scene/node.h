#pragma once

#include <span>
#include <vector>

#include "base/intrusive.h"
#include "transform_storage.h"

namespace spark::scene {

class Scene;
class Node;
using NodeHandle = IntrusivePtr<Node>;

class Node : public IntrusivePtrEnabled<Node>
{
public:
    ~Node();
    Node(const Node&)            = delete;
    Node& operator=(const Node&) = delete;
    Node(Node&&)                 = delete;
    Node& operator=(Node&&)      = delete;

    [[nodiscard]] Transform&                  GetTransform();
    [[nodiscard]] const Transform&            GetTransform() const;
    [[nodiscard]] const glm::mat4&            GetWorldTransform() const;
    [[nodiscard]] TransformIndex              GetTransformIndex() const { return m_transformIndex; }
    [[nodiscard]] Node*                       GetParent() const { return m_parent; }
    [[nodiscard]] std::span<const NodeHandle> GetChildren() const { return m_children; }
    [[nodiscard]] bool                        AddChild(NodeHandle child);
    [[nodiscard]] NodeHandle                  RemoveChild(Node* child);
    [[nodiscard]] Scene&                      GetScene() const { return *m_scene; }

private:
    friend class Scene;
    Node(Scene& scene, TransformIndex index) noexcept;

    Scene*                  m_scene;
    Node*                   m_parent = nullptr;
    std::vector<NodeHandle> m_children;
    TransformIndex          m_transformIndex;
};

}  // namespace spark::scene
