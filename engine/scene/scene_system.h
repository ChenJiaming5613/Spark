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

    [[nodiscard]] Scene*       CreateScene();
    [[nodiscard]] bool         DestroyScene(Scene* scene);
    [[nodiscard]] bool         SetActiveScene(Scene* scene);
    [[nodiscard]] Scene*       GetActiveScene();
    [[nodiscard]] const Scene* GetActiveScene() const;
    [[nodiscard]] uint32_t     GetSceneCount() const;
    [[nodiscard]] Scene*       GetScene(uint32_t index);
    [[nodiscard]] const Scene* GetScene(uint32_t index) const;

private:
    std::vector<std::unique_ptr<Scene>> m_scenes;
    Scene*                              m_activeScene = nullptr;
};

}  // namespace spark::scene
