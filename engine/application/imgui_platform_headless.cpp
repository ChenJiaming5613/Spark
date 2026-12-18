#include "application/imgui.h"

#include <imgui.h>
#include "application/application.h"

namespace spark::application {

struct ApplicationUiAccess
{
    static bool  Enabled(const Application& app) { return app.m_enableUi; }
    static auto& Platform(Application& app) { return app.m_platform; }
};

namespace {
class ImGuiPlatformHeadless final : public render::ImGuiPlatform
{
public:
    explicit ImGuiPlatformHeadless(ApplicationPlatform& platform)
        : m_platform(platform)
    {
    }

    bool Init() override
    {
        auto& io       = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        return true;
    }

    void NewFrame() override
    {
        auto& io = ImGui::GetIO();
        io.DisplaySize =
            ImVec2(static_cast<float>(m_platform.GetSurfaceWidth()), static_cast<float>(m_platform.GetSurfaceHeight()));
        io.DisplayFramebufferScale = ImVec2(1.F, 1.F);
        io.DeltaTime               = 1.F / 60.F;
    }

    void AttachInput(const event::InputFilter&) override {}
    void DetachInput() override {}
    void Shutdown() override {}

private:
    ApplicationPlatform& m_platform;
};
}  // namespace

bool CreateImGuiPlatform(Application& app, std::unique_ptr<render::ImGuiPlatform>& out)
{
    if(out)
        return false;
    if(ApplicationUiAccess::Enabled(app))
        out = std::make_unique<ImGuiPlatformHeadless>(ApplicationUiAccess::Platform(app));
    return true;
}

}  // namespace spark::application
