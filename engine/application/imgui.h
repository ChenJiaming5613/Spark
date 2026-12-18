#pragma once

#include <memory>

#include "render/ui/imgui_platform.h"

namespace spark::application {

class Application;

// After WSI initialization, create the selected adapter. Success with an
// empty result means UI was disabled. The caller owns the adapter and keeps
// it alive until RenderSystem shuts down. An occupied output is rejected.
[[nodiscard]] bool CreateImGuiPlatform(Application& app, std::unique_ptr<render::ImGuiPlatform>& out);

}  // namespace spark::application
