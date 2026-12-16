#pragma once

#include "scene/prefab.h"

namespace spark::asset {

struct GLTFImportOptions
{
    uint32_t sceneIndex = scene::InvalidIndex;
};

// Reads through the registered file system. Failure leaves output untouched.
[[nodiscard]] bool ImportGLTF(const char* path, scene::PrefabData& output, const GLTFImportOptions& options = {});

}  // namespace spark::asset
