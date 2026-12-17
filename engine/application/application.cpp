#include "application.h"
#include <system_error>
#include "base/log.h"
#include "utils/frame_clock.h"
#include "utils/png_writer.h"
#include "file_system_sdl3.h"
#include "wsi_platform_headless.h"
#include "wsi_platform_sdl3.h"

namespace spark::application {

std::unique_ptr<rhi::WSIPlatform> Application::CreateWSIPlatform(const RunConfig& config)
{
    if(config.wsiPlatformType == WSIPlatformType::Headless)
        return std::make_unique<WSIPlatformHeadless>();
    return std::make_unique<WSIPlatformSDL3>();
}

std::unique_ptr<utils::IFileSystem> Application::CreateFileSystem()
{
    return std::make_unique<FileSystemSDL3>();
}

WindowInput Application::GetWindowInput() const
{
    if(const auto* sdl3 = dynamic_cast<const WSIPlatformSDL3*>(m_wsiPlatform.get()))
        return sdl3->GetWindowInput();
    return {};
}

bool Application::SetRelativeMouseMode(bool enabled)
{
    if(auto* sdl3 = dynamic_cast<WSIPlatformSDL3*>(m_wsiPlatform.get()))
        return sdl3->SetRelativeMouseMode(enabled);
    return !enabled;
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

    m_wsiPlatform = CreateWSIPlatform(m_config);
    if(!m_wsiPlatform || !m_wsiPlatform->Init(GetName(), m_config.width, m_config.height))
    {
        SPARK_LOG_ERROR("Failed to initialize the WSI platform.");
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

    m_wsi.SetWSIPlatform(m_wsiPlatform.get());
    m_wsi.SetHeadless(m_config.wsiPlatformType == WSIPlatformType::Headless);
    if(!m_wsi.Init())
    {
        SPARK_LOG_ERROR("Failed to initialize WSI.");
        return false;
    }

    utils::FrameClock clock(m_config.wsiPlatformType == WSIPlatformType::Headless);
    uint64_t          completedFrames = 0;

    while(m_wsiPlatform->PollEvents())
    {
        if(!m_wsi.BeginFrame())
        {
            SPARK_LOG_ERROR("Failed to begin frame.");
            return false;
        }

        const auto [deltaTime, elapsedTime] = clock.Next();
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
