#include "application.h"
#include <chrono>
#include <optional>
#include "file_system_sdl3.h"
#include "wsi_platform_sdl3.h"
#include "utils/file.h"
#include "utils/log.h"

namespace spark::application {

std::unique_ptr<rhi::WSIPlatform> Application::CreateWSIPlatform()
{
    return std::make_unique<WSIPlatformSDL3>();
}

std::unique_ptr<utils::IFileSystem> Application::CreateFileSystem()
{
    return std::make_unique<FileSystemSDL3>();
}

bool Application::Run()
{
    static bool s_runStarted = false;
    if(s_runStarted)
    {
        SPARK_LOG_ERROR("Application::Run() was called more than once.");
        return false;
    }
    s_runStarted = true;

    m_wsiPlatform = CreateWSIPlatform();
    if(!m_wsiPlatform || !m_wsiPlatform->Init(GetName(), GetDefaultWidth(), GetDefaultHeight()))
    {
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
    if(!m_wsi.Init())
    {
        return false;
    }

    using Clock   = std::chrono::steady_clock;
    using Seconds = std::chrono::duration<double>;
    std::optional<Clock::time_point> firstFrame;
    Clock::time_point                previousFrame{};

    while(m_wsiPlatform->PollEvents())
    {
        if(!m_wsi.BeginFrame())
        {
            SPARK_LOG_ERROR("Failed to begin frame.");
            return false;
        }

        const auto now = Clock::now();
        if(!firstFrame)
        {
            firstFrame    = now;
            previousFrame = now;
        }
        const double deltaTime   = Seconds(now - previousFrame).count();
        const double elapsedTime = Seconds(now - *firstFrame).count();
        previousFrame            = now;

        if(!RenderFrame(deltaTime, elapsedTime))
        {
            SPARK_LOG_ERROR("Failed to render frame.");
            return false;
        }

        if(!m_wsi.EndFrame())
        {
            SPARK_LOG_ERROR("Failed to end frame.");
            return false;
        }
    }

    return true;
}

}  // namespace spark::application
