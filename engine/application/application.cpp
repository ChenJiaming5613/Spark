#include "application.h"

#include <cstdio>
#include <string_view>
#include "base/log.h"
#include "profiler/profiler.h"
#include "utils/frame_clock.h"

#if SPARK_HEADLESS
#include <limits>
#include "headless_options.h"
#include "utils/png_writer.h"
#endif

namespace spark::application {

bool Application::PrefersTouchInput() const
{
    return m_platform.PrefersTouchInput();
}

bool Application::SetRelativeMouseMode(bool enabled)
{
    return m_platform.SetRelativeMouseMode(enabled);
}

bool Application::Run(int argc, char** argv)
{
    if(m_runStarted)
    {
        SPARK_LOG_ERROR("Application::Run() was called more than once.");
        return false;
    }
    m_runStarted = true;
    SPARK_PROFILE_THREAD("Main");

    auto width  = GetDefaultWidth();
    auto height = GetDefaultHeight();
#if SPARK_HEADLESS
    constexpr auto usage =
        "Usage: sample --capture-frame N --output PATH [--width W] [--height H] [--ui]\n"
        "N starts at 1. Assets and relative output paths use the working directory.";
    if(argc == 2 && std::string_view(argv[1]) == "--help")
    {
        std::puts(usage);
        return true;
    }
    HeadlessOptions options;
    std::string     error;
    if(!ParseHeadlessOptions(argc, argv, options, error))
    {
        std::fprintf(stderr, "%s\n%s\n", error.c_str(), usage);
        return false;
    }
    if(options.width)
        width = options.width;
    if(options.height)
        height = options.height;
    // stb's PNG encoder uses signed int lengths, including a filter byte per row.
    if(!width || !height || (uint64_t(width) * 4 + 1) > uint64_t((std::numeric_limits<int>::max)()) / height)
    {
        SPARK_LOG_ERROR("Invalid PNG extent {}x{}", width, height);
        return false;
    }
    m_enableUi               = options.enableUi;
    uint64_t completedFrames = 0;
#else
    for(int i = 1; i < argc; ++i)
    {
        const std::string_view arg(argv[i]);
        if(arg == "--capture-frame" || arg == "--output" || arg == "--ui" || arg == "--width" || arg == "--height")
        {
            SPARK_LOG_ERROR("{} requires a Headless build (SPARK_HEADLESS=ON)", arg);
            return false;
        }
    }
#endif
    // Install the tracker before Init and before any PollEvents: WSI init may
    // poll while waiting for a suspended surface to recover.
    m_platform.SetInputTracker(m_inputTracker);
    if(!m_platform.Init(GetName(), width, height))
    {
        SPARK_LOG_ERROR("Failed to initialize the platform.");
        return false;
    }

    if(!m_fileSystem.Init())
    {
        SPARK_LOG_ERROR("Failed to create the application file system.");
        return false;
    }
    struct FileSystemRegistration
    {
        explicit FileSystemRegistration(utils::IFileSystem* fileSystem) { utils::SetFileSystem(fileSystem); }
        ~FileSystemRegistration() { utils::SetFileSystem(nullptr); }
    } fileSystemRegistration(&m_fileSystem);

    m_wsi.SetWSIPlatform(&m_platform);
    m_wsi.SetHeadless(SPARK_HEADLESS != 0);
    if(!m_wsi.Init())
    {
        if(m_platform.m_closeRequested)
        {
            m_inputTracker.DispatchCurrentState(0.F);
            return SPARK_HEADLESS == 0;
        }
        SPARK_LOG_ERROR("Failed to initialize WSI.");
        return false;
    }

    struct RunScope
    {
        Application& app;
        ~RunScope() { app.FinishRun(); }
    } runScope{*this};

    m_platform.SyncInitialState();
    utils::FrameClock clock(SPARK_HEADLESS != 0);

    for(;;)
    {
        // Previous frame's deferred events, then clear edges/increments BEFORE
        // polling so this frame's device events survive into DispatchCurrentState.
        m_eventManager.DispatchQueued();
        m_inputTracker.BeginFrame();

        bool alive = false;
        {
            SPARK_PROFILE_SCOPE("PollFrameEvents");
            alive = m_platform.PollFrameEvents();
        }
        bool ready = false;
        if(alive)
        {
            SPARK_PROFILE_SCOPE("WSI::BeginFrame");
            ready = m_wsi.BeginFrame();
        }
        if(!alive || m_platform.m_closeRequested)
        {
            // Also deliver close if the swapchain restore loop consumed it.
            m_inputTracker.DispatchCurrentState(0.F);
            m_eventManager.DispatchQueued();
            break;
        }

        if(!ready)
        {
            SPARK_LOG_ERROR("Failed to begin frame.");
            return false;
        }

        const auto [deltaTime, elapsedTime] = clock.Next();

        {
            SPARK_PROFILE_SCOPE("Application::PrepareFrame");
            if(!PrepareFrame())
            {
                SPARK_LOG_ERROR("Failed to prepare frame.");
                return false;
            }
        }

        {
            SPARK_PROFILE_SCOPE("InputTracker::DispatchCurrentState");
            m_inputTracker.DispatchCurrentState(static_cast<float>(deltaTime));
        }

        {
            SPARK_PROFILE_SCOPE("Application::RenderFrame");
            if(!RenderFrame(deltaTime, elapsedTime))
            {
                SPARK_LOG_ERROR("Failed to render frame.");
                return false;
            }
        }

#if SPARK_HEADLESS
        const bool         capture = completedFrames + 1 == options.captureFrame;
        rhi::CapturedFrame pixels;
        {
            SPARK_PROFILE_SCOPE("WSI::EndFrame");
            if(!m_wsi.EndFrame(capture ? &pixels : nullptr))
            {
                SPARK_LOG_ERROR("Failed to end frame.");
                return false;
            }
        }
        SPARK_PROFILE_FRAME();

        ++completedFrames;
        if(capture)
        {
            const bool bgra = pixels.format == VK_FORMAT_B8G8R8A8_SRGB || pixels.format == VK_FORMAT_B8G8R8A8_UNORM;
            if(!utils::WritePng(options.output, pixels.width, pixels.height, pixels.rowPitch, bgra, pixels.bytes, error))
            {
                SPARK_LOG_ERROR("Failed to write PNG: {}", error);
                return false;
            }
            return true;
        }
#else
        {
            SPARK_PROFILE_SCOPE("WSI::EndFrame");
            if(!m_wsi.EndFrame())
            {
                SPARK_LOG_ERROR("Failed to end frame.");
                return false;
            }
        }
        SPARK_PROFILE_FRAME();
#endif
    }

    // Headless must reach the requested frame; a windowed run ends on a normal quit.
    return SPARK_HEADLESS == 0;
}

}  // namespace spark::application
