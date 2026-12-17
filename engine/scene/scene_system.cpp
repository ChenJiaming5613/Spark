#include "scene_system.h"

#include <algorithm>

namespace spark::scene {

Scene* SceneSystem::CreateScene()
{
    auto* scene = m_scenes.emplace_back(std::make_unique<Scene>()).get();
    if(m_scenes.size() == 1)
        m_activeScene = scene;
    return scene;
}

bool SceneSystem::DestroyScene(Scene* scene)
{
    const auto it = std::find_if(m_scenes.begin(), m_scenes.end(), [scene](const auto& s) { return s.get() == scene; });
    if(it == m_scenes.end())
        return false;
    if(scene == m_activeScene)
        m_activeScene = nullptr;
    m_scenes.erase(it);
    return true;
}

bool SceneSystem::SetActiveScene(Scene* scene)
{
    if(scene != nullptr
       && std::none_of(m_scenes.begin(), m_scenes.end(), [scene](const auto& p) { return p.get() == scene; }))
        return false;
    m_activeScene = scene;
    return true;
}

Scene* SceneSystem::GetActiveScene()
{
    return m_activeScene;
}

const Scene* SceneSystem::GetActiveScene() const
{
    return m_activeScene;
}

uint32_t SceneSystem::GetSceneCount() const
{
    return static_cast<uint32_t>(m_scenes.size());
}

Scene* SceneSystem::GetScene(uint32_t index)
{
    return index < m_scenes.size() ? m_scenes[index].get() : nullptr;
}

const Scene* SceneSystem::GetScene(uint32_t index) const
{
    return index < m_scenes.size() ? m_scenes[index].get() : nullptr;
}
}  // namespace spark::scene
