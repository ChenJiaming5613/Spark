#pragma once

#include <memory>

#include "scene.h"

namespace spark::scene {

class SceneSystem
{
public:
    SceneSystem()                              = default;
    SceneSystem(const SceneSystem&)            = delete;
    SceneSystem& operator=(const SceneSystem&) = delete;

    [[nodiscard]] Scene*             CreateScene();
    [[nodiscard]] bool               DestroyScene(Scene* scene);
    [[nodiscard]] MeshStorage&       GetMeshStorage() { return m_meshStorage; }
    [[nodiscard]] const MeshStorage& GetMeshStorage() const { return m_meshStorage; }
    [[nodiscard]] bool               RegisterPrefab(PrefabData&& data, Prefab& output);

private:
    MeshStorage                         m_meshStorage;
    std::vector<std::unique_ptr<Scene>> m_scenes;
};

}  // namespace spark::scene
