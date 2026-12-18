#pragma once

#include <memory>
#include <string>

#include "event/input_tracker.h"
#include "rhi/wsi.h"

namespace spark::application {

// Application-level platform contract. Extends the RHI WSI platform with the
// device-input hook and relative-mouse control. No input types leak into RHI.
class ApplicationPlatform final : public rhi::WSIPlatform
{
public:
    ApplicationPlatform();
    ~ApplicationPlatform() override;
    ApplicationPlatform(const ApplicationPlatform&)            = delete;
    ApplicationPlatform& operator=(const ApplicationPlatform&) = delete;

    bool                     Init(const std::string& title, uint32_t width, uint32_t height) override;
    bool                     PollEvents() override;
    VkSurfaceKHR             CreateSurface(VkInstance instance) override;
    std::vector<const char*> GetInstanceExtensions() override;
    std::vector<const char*> GetDeviceExtensions() override;
    uint32_t                 GetSurfaceWidth() override { return m_width; }
    uint32_t                 GetSurfaceHeight() override { return m_height; }
    bool                     ConsumeResizeRequest() override;
    [[nodiscard]] bool       PrefersTouchInput() const;

    // Installed by Application before Init() and before any PollEvents().
    void SetInputTracker(event::InputTracker& tracker) { m_inputTracker = &tracker; }

    // Returns true only after the platform actually changed the mode.
    bool SetRelativeMouseMode(bool enabled);

    // Seed initial focus/window size after Init, before the first business frame.
    void SyncInitialState();

private:
    friend struct ApplicationUiAccess;
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    uint32_t              m_width          = 0;
    uint32_t              m_height         = 0;
    event::InputTracker*  m_inputTracker   = nullptr;
    bool                  m_closeRequested = false;
    bool                  m_pollingFrame   = false;

    friend class Application;
    // WSI calls PollEvents directly while waiting for a nonzero surface.
    // Only the application pump collects gestures for a rendered frame.
    bool PollFrameEvents()
    {
        m_pollingFrame   = true;
        const bool alive = PollEvents();
        m_pollingFrame   = false;
        return alive;
    }
};

}  // namespace spark::application
