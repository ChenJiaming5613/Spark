#pragma once

#include "application/application_platform.h"
#include "rhi/wsi.h"

#include <functional>
#include <string>
#include <vector>

struct SDL_Window;
typedef union SDL_Event SDL_Event;

namespace spark::application {

class ApplicationPlatformSDL3 final : public ApplicationPlatform
{
public:
    ~ApplicationPlatformSDL3() override;
    bool                     Init(const std::string& title, uint32_t width, uint32_t height) override;
    bool                     PollEvents() override;
    VkSurfaceKHR             CreateSurface(VkInstance instance) override;
    std::vector<const char*> GetInstanceExtensions() override;
    uint32_t                 GetSurfaceWidth() override { return m_width; }
    uint32_t                 GetSurfaceHeight() override { return m_height; }
    bool                     ConsumeResizeRequest() override;

    [[nodiscard]] SDL_Window* GetSdlWindow() const { return m_window; }

    bool SetRelativeMouseMode(bool enabled) override;

    // Single, clearable native-event callback for the UI backend. Always
    // receives every SDL event, including those filtered from the business layer.
    using NativeEventCallback = std::function<void(const SDL_Event&)>;
    void SetNativeEventCallback(NativeEventCallback callback);
    void ClearNativeEventCallback();

    // Seed focus and window size into the tracker during Init (WSI may poll
    // before the first business frame).
    void SyncInitialState() override;

private:
    [[nodiscard]] bool IsOurWindow(uint32_t windowId) const;

    SDL_Window* m_window          = nullptr;
    uint32_t    m_width           = 0;
    uint32_t    m_height          = 0;
    bool        m_resizeRequested = false;
    bool        m_relativeEnabled = false;

    NativeEventCallback m_nativeCallback;
};

}  // namespace spark::application
