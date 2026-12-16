#include "scene_system.h"

#include <algorithm>
#include <cmath>

namespace spark::scene {

Scene* SceneSystem::CreateScene()
{
    return m_scenes.emplace_back(std::make_unique<Scene>(m_meshStorage)).get();
}

bool SceneSystem::DestroyScene(Scene* scene)
{
    const auto it = std::find_if(m_scenes.begin(), m_scenes.end(), [scene](const auto& s) { return s.get() == scene; });
    if(it == m_scenes.end())
        return false;
    m_scenes.erase(it);
    return true;
}

bool SceneSystem::RegisterPrefab(PrefabData&& data, Prefab& output)
{
    auto& meshes = m_meshStorage.m_meshes;
    if(data.meshes.size() > InvalidIndex - meshes.size() || data.nodes.size() > InvalidIndex)
        return false;
    for(size_t i = 0; i < data.nodes.size(); ++i)
    {
        const auto& n = data.nodes[i];
        if((n.parent != InvalidIndex && n.parent >= i) || (n.mesh != InvalidIndex && n.mesh >= data.meshes.size()))
            return false;
        const float norm = glm::dot(n.local.rotation, n.local.rotation);
        if(!std::isfinite(norm) || std::abs(norm - 1.f) > 1e-4f)
            return false;
        for(int j = 0; j < 3; ++j)
            if(!std::isfinite(n.local.translation[j]) || !std::isfinite(n.local.scale[j]))
                return false;
    }
    for(const auto& mesh : data.meshes)
        if(!MeshStorage::Validate(mesh))
            return false;

    // Validate and reserve before publishing any IDs.
    Prefab result;
    result.m_owner = &m_meshStorage;
    result.m_meshes.reserve(data.meshes.size());
    meshes.reserve(meshes.size() + data.meshes.size());
    for(auto& mesh : data.meshes)
    {
        result.m_meshes.push_back({m_meshStorage.GetMeshCount()});
        meshes.push_back(std::move(mesh));
    }
    result.m_nodes = std::move(data.nodes);
    output         = std::move(result);
    return true;
}

}  // namespace spark::scene
