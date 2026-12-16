#include "scene.h"

#include <cstdlib>
#include <new>

#include "base/log.h"

namespace spark::scene {
namespace {

void UpdateNode(const Node& node, const glm::mat4& parentWorld, TransformStorage& storage)
{
    auto& world = storage.GetWorldTransform(node.GetTransformIndex());
    world       = parentWorld * node.GetTransform().ToMatrix();
    for(const auto& child : node.GetChildren())
        UpdateNode(*child, world, storage);
}

}  // namespace

Scene::Scene()
    : m_rootNode(AllocateNode())
{
    if(!m_rootNode)
    {
        SPARK_LOG_CRITICAL("Failed to allocate scene root.");
        std::abort();
    }
}

Scene::~Scene() = default;

NodeHandle Scene::AllocateNode()
{
    const TransformIndex index = m_transformStorage.Allocate();
    if(index == InvalidTransformIndex)
        return {};

    auto* node = new(std::nothrow) Node(*this, index);
    if(!node)
        m_transformStorage.Free(index);
    return NodeHandle(node);
}

NodeHandle Scene::CreateNode()
{
    return CreateNode(m_rootNode.Get());
}

NodeHandle Scene::CreateNode(Node* parent)
{
    if(!parent || &parent->GetScene() != this)
        return {};

    auto node = AllocateNode();
    if(!node || !parent->AddChild(node))
        return {};
    return node;
}

void Scene::UpdateTransforms()
{
    UpdateNode(*m_rootNode, glm::mat4(1.f), m_transformStorage);
}

}  // namespace spark::scene
