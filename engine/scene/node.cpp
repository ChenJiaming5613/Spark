#include "node.h"

#include <algorithm>
#include <utility>

#include "scene.h"

namespace spark::scene {

Node::Node(Scene& scene, TransformIndex index) noexcept
    : m_scene(&scene)
    , m_transformIndex(index)
{
}

Node::~Node()
{
    for(auto& child : m_children)
        child->m_parent = nullptr;
    m_children.clear();
    m_scene->m_transformStorage.Free(m_transformIndex);
}

Transform& Node::GetTransform()
{
    return m_scene->m_transformStorage.GetTransform(m_transformIndex);
}

const Transform& Node::GetTransform() const
{
    return m_scene->m_transformStorage.GetTransform(m_transformIndex);
}

const glm::mat4& Node::GetWorldTransform() const
{
    return m_scene->m_transformStorage.GetWorldTransform(m_transformIndex);
}

bool Node::AddChild(NodeHandle child)
{
    if(!child || child->m_scene != m_scene || child->m_parent || child == m_scene->m_rootNode)
        return false;

    for(const Node* ancestor = this; ancestor; ancestor = ancestor->m_parent)
        if(ancestor == child.Get())
            return false;

    m_children.push_back(std::move(child));
    m_children.back()->m_parent = this;
    return true;
}

NodeHandle Node::RemoveChild(Node* child)
{
    const auto found = std::find_if(m_children.begin(), m_children.end(),
                                    [child](const NodeHandle& candidate) { return candidate.Get() == child; });
    if(found == m_children.end())
        return {};

    NodeHandle result = std::move(*found);
    m_children.erase(found);
    result->m_parent = nullptr;
    return result;
}

}  // namespace spark::scene
