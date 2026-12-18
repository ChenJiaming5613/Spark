#pragma once

#include <memory>

namespace spark::application {
class Application;
}
namespace spark::render {
class ImGuiPlatform;
}

namespace spark::application {

// Creates the window-mode ImGui platform adapter. Headless succeeds with an
// empty out parameter; unknown or invalid platforms fail. Requires `out` to
// be empty and the WSI to be ready. Does not create an ImGui context.
[[nodiscard]] bool CreateImGuiPlatform(Application& app, std::unique_ptr<render::ImGuiPlatform>& out);

}  // namespace spark::application
