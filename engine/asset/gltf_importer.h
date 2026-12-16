#pragma once

#include "scene/scene.h"

namespace spark::asset {

struct GLTFImportOptions
{
    uint32_t sceneIndex = scene::InvalidIndex;
};

// Reads through the registered file system. Returns a synthetic root or an empty entity without changing the scene.
[[nodiscard]] flecs::entity ImportGLTF(scene::Scene& scene, const char* path, const GLTFImportOptions& options = {});

}  // namespace spark::asset
