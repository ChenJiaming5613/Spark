#pragma once

#include <string>

#include "event/input_tracker.h"
#include "rhi/wsi.h"

namespace spark::application {

// Application-level platform contract. Extends the RHI WSI platform with the
// device-input hook and relative-mouse control. No input types leak into RHI.
class ApplicationPlatform : public rhi::WSIPlatform
{
public:
    // Installed by Application before Init() and before any PollEvents().
    void SetInputTracker(event::InputTracker& tracker) { m_inputTracker = &tracker; }

    // Returns true only after the platform actually changed the mode.
    virtual bool SetRelativeMouseMode(bool enabled) = 0;

    // Seed initial focus/window size after Init, before the first business frame.
    virtual void SyncInitialState() = 0;

protected:
    event::InputTracker* m_inputTracker   = nullptr;
    bool                 m_closeRequested = false;
    bool                 m_pollingFrame   = false;

private:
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
