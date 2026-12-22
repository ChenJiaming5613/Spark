#pragma once

#include <memory>

#include "editor/imgui_platform.h"

namespace spark::application {

class Application;

// After WSI initialization, create the selected adapter. Success with an
// empty result means UI was disabled. The caller owns the adapter and keeps
// it alive until editor::ImGuiLayer shuts down. An occupied output is rejected.
[[nodiscard]] bool CreateImGuiPlatform(Application& app, std::unique_ptr<editor::ImGuiPlatform>& out);

}  // namespace spark::application
