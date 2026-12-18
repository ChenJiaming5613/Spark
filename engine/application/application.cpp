#include "application.h"
#include <system_error>
#include "base/log.h"
#include "utils/frame_clock.h"
#include "utils/png_writer.h"
#include "file_system_sdl3.h"
#include "application_platform_headless.h"
#include "application_platform_sdl3.h"

namespace spark::application {

std::unique_ptr<ApplicationPlatform> Application::CreateApplicationPlatform(const RunConfig& config)
{
    if(config.wsiPlatformType == WSIPlatformType::Headless)
        return std::make_unique<ApplicationPlatformHeadless>();
    return std::make_unique<ApplicationPlatformSDL3>();
}

std::unique_ptr<utils::IFileSystem> Application::CreateFileSystem()
{
    return std::make_unique<FileSystemSDL3>();
}

bool Application::PrefersTouchInput() const
{
#if defined(__ANDROID__)
    const auto* window = dynamic_cast<const ApplicationPlatformSDL3*>(m_platform.get());
    return window && window->GetSdlWindow();
#else
    return false;
#endif
}

bool Application::SetRelativeMouseMode(bool enabled)
{
    return m_platform ? m_platform->SetRelativeMouseMode(enabled) : !enabled;
}

bool Application::Run()
{
    if(m_runStarted)
    {
        SPARK_LOG_ERROR("Application::Run() was called more than once.");
        return false;
    }
    m_runStarted = true;

    const auto      configPath = ResolveRunConfigPath();
    std::error_code configError;
    std::string     errorMsg;
    if(!std::filesystem::exists(configPath, configError))
    {
        SPARK_LOG_INFO("Run config not found at {}; using default settings.", configPath.string());
        LoadDefaultRunConfig(GetDefaultWidth(), GetDefaultHeight(), m_config);
    }
    else
    {
        if(!LoadRunConfig(configPath, GetDefaultWidth(), GetDefaultHeight(), m_config, errorMsg))
        {
            SPARK_LOG_ERROR("Failed to load configuration from {}: {}; using default settings.", configPath.string(), errorMsg);
            LoadDefaultRunConfig(GetDefaultWidth(), GetDefaultHeight(), m_config);
        }
    }

    m_platform = CreateApplicationPlatform(m_config);
    if(!m_platform)
    {
        SPARK_LOG_ERROR("Failed to create the application platform.");
        return false;
    }
    // Install the tracker before Init and before any PollEvents: WSI init may
    // poll while waiting for a suspended surface to recover.
    m_platform->SetInputTracker(m_inputTracker);
    if(!m_platform->Init(GetName(), m_config.width, m_config.height))
    {
        SPARK_LOG_ERROR("Failed to initialize the platform.");
        return false;
    }

    m_fileSystem = CreateFileSystem();
    if(!m_fileSystem)
    {
        SPARK_LOG_ERROR("Failed to create the application file system.");
        return false;
    }
    struct FileSystemRegistration
    {
        explicit FileSystemRegistration(utils::IFileSystem* fileSystem) { utils::SetFileSystem(fileSystem); }
        ~FileSystemRegistration() { utils::SetFileSystem(nullptr); }
    } fileSystemRegistration(m_fileSystem.get());

    m_wsi.SetWSIPlatform(m_platform.get());
    m_wsi.SetHeadless(m_config.wsiPlatformType == WSIPlatformType::Headless);
    if(!m_wsi.Init())
    {
        if(m_platform->m_closeRequested)
        {
            m_inputTracker.DispatchCurrentState(0.F);
            return true;
        }
        SPARK_LOG_ERROR("Failed to initialize WSI.");
        return false;
    }

    m_platform->SyncInitialState();
    utils::FrameClock clock(m_config.wsiPlatformType == WSIPlatformType::Headless);
    uint64_t          completedFrames = 0;

    for(;;)
    {
        // Previous frame's deferred events, then clear edges/increments BEFORE
        // polling so this frame's device events survive into DispatchCurrentState.
        m_eventManager.DispatchQueued();
        m_inputTracker.BeginFrame();

        const bool alive = m_platform->PollFrameEvents();
        const bool ready = alive && m_wsi.BeginFrame();
        if(!alive || m_platform->m_closeRequested)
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

        if(!PrepareFrame())
        {
            SPARK_LOG_ERROR("Failed to prepare frame.");
            return false;
        }

        m_inputTracker.DispatchCurrentState(static_cast<float>(deltaTime));

        if(!RenderFrame(deltaTime, elapsedTime))
        {
            SPARK_LOG_ERROR("Failed to render frame.");
            return false;
        }

        const bool capture = m_config.wsiPlatformType == WSIPlatformType::Headless && completedFrames + 1 == m_config.captureFrameId;
        rhi::CapturedFrame pixels;
        if(!m_wsi.EndFrame(capture ? &pixels : nullptr))
        {
            SPARK_LOG_ERROR("Failed to end frame.");
            return false;
        }

        ++completedFrames;
        if(capture)
        {
            std::string error;
            const bool  bgra = pixels.format == VK_FORMAT_B8G8R8A8_SRGB || pixels.format == VK_FORMAT_B8G8R8A8_UNORM;
            if(!utils::WritePng(m_config.path, pixels.width, pixels.height, pixels.rowPitch, bgra, pixels.bytes, error))
            {
                SPARK_LOG_ERROR("Failed to write PNG: {}", error);
                return false;
            }
            return true;
        }
    }

    // Headless must reach the requested frame; a windowed run ends on a normal quit.
    return m_config.wsiPlatformType != WSIPlatformType::Headless;
}

}  // namespace spark::application
