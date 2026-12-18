#pragma once

#include <memory>
#include <string>

#include "application/application_platform.h"
#include "base/log.h"
#include "event/event_manager.h"
#include "event/input_state.h"
#include "event/input_tracker.h"
#include "rhi/wsi.h"
#include "run_config.h"
#include "utils/file.h"

namespace spark::application {

class Application
{
public:
    virtual ~Application() = default;

    bool Run();

    rhi::WSI& GetWSI() { return m_wsi; }

    [[nodiscard]] event::EventManager&     GetEventManager() { return m_eventManager; }
    [[nodiscard]] const event::InputState& GetInputState() const { return m_inputTracker.GetState(); }
    void SetInputFilter(const event::InputFilter* filter) { m_inputTracker.SetInputFilter(filter); }
    // Initial input hint only. Real touch events remain available on all platforms.
    [[nodiscard]] bool PrefersTouchInput() const;
    bool SetRelativeMouseMode(bool enabled);

    virtual std::string GetName() { return "SparkApp"; }
    virtual uint32_t    GetDefaultWidth() { return 1280; }
    virtual uint32_t    GetDefaultHeight() { return 720; }

protected:
    virtual std::unique_ptr<ApplicationPlatform> CreateApplicationPlatform(const RunConfig& config);
    virtual std::unique_ptr<utils::IFileSystem>  CreateFileSystem();

    // Called after PollEvents but before input dispatch. UI samples override
    // this to run ImGui NewFrame and register hit regions.
    virtual bool PrepareFrame() { return true; }

    virtual bool RenderFrame(double deltaTime, double elapsedTime) = 0;

private:
    // Declaration order is construction order: event system outlives the
    // platform and WSI (which borrow the tracker/platform).
    event::EventManager                  m_eventManager;
    event::InputTracker                  m_inputTracker{m_eventManager};
    RunConfig                            m_config;
    std::unique_ptr<ApplicationPlatform> m_platform;
    std::unique_ptr<utils::IFileSystem>  m_fileSystem;
    rhi::WSI                             m_wsi;
    bool                                 m_runStarted = false;
};

}  // namespace spark::application

#ifdef __ANDROID__
#define SPARK_APPLICATION_MAIN(UserMain)                                                                               \
    extern "C" int SparkApplicationMain(int argc, char* argv[])                                                        \
    {                                                                                                                  \
        spark::InitializeLog();                                                                                        \
        const int result = (UserMain)(argc, argv);                                                                     \
        spark::ShutdownLog();                                                                                          \
        return result;                                                                                                 \
    }
#else
#define SPARK_APPLICATION_MAIN(UserMain)                                                                               \
    int main(int argc, char* argv[])                                                                                   \
    {                                                                                                                  \
        spark::InitializeLog();                                                                                        \
        const int result = (UserMain)(argc, argv);                                                                     \
        spark::ShutdownLog();                                                                                          \
        return result;                                                                                                 \
    }
#endif
