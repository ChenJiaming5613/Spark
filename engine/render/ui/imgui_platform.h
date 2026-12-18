#pragma once

namespace spark::event {
class InputFilter;
}

namespace spark::render {

// Platform bridge borrowed by ImGuiLayer. The owner keeps this object alive
// and at a stable address for the whole UI lifetime; no copy or move.
class ImGuiPlatform
{
public:
    virtual ~ImGuiPlatform()                       = default;
    ImGuiPlatform(const ImGuiPlatform&)            = delete;
    ImGuiPlatform& operator=(const ImGuiPlatform&) = delete;
    ImGuiPlatform(ImGuiPlatform&&)                 = delete;
    ImGuiPlatform& operator=(ImGuiPlatform&&)      = delete;

    // Called after the ImGui context exists but before GPU backend setup.
    [[nodiscard]] virtual bool Init()     = 0;
    virtual void               NewFrame() = 0;

    // Installs the native event callback and the single input-filter slot.
    virtual void AttachInput(const event::InputFilter& filter) = 0;
    virtual void DetachInput()                                 = 0;

    [[nodiscard]] virtual bool UsesTouch() const = 0;
    virtual void               Shutdown()        = 0;

protected:
    ImGuiPlatform() = default;
};

}  // namespace spark::render
