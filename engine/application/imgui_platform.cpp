#include "application/imgui_platform.h"

#include "application/application.h"
#include "application/application_platform_headless.h"
#include "application/application_platform_sdl3.h"
#include "application/imgui_platform_sdl3.h"
#include "render/ui/imgui_platform.h"

namespace spark::application {

bool CreateImGuiPlatform(Application& app, std::unique_ptr<render::ImGuiPlatform>& out)
{
    if(out)
        return false;

    auto& platform = app.GetWSI().GetWSIPlatform();
    if(auto* window = dynamic_cast<ApplicationPlatformSDL3*>(&platform))
    {
        if(!window->GetSdlWindow())
            return false;
        out = std::make_unique<ImGuiPlatformSDL3>(app);
        return true;
    }
    return dynamic_cast<ApplicationPlatformHeadless*>(&platform) != nullptr;
}

}  // namespace spark::application
