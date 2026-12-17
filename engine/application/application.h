#pragma once

#include <memory>
#include <string>
#include "application/window_input.h"
#include "base/log.h"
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

    virtual std::string GetName() { return "SparkApp"; }
    virtual uint32_t    GetDefaultWidth() { return 1280; }
    virtual uint32_t    GetDefaultHeight() { return 720; }

protected:
    virtual std::unique_ptr<rhi::WSIPlatform>   CreateWSIPlatform(const RunConfig& config);
    virtual std::unique_ptr<utils::IFileSystem> CreateFileSystem();

    [[nodiscard]] WindowInput GetWindowInput() const;
    bool                      SetRelativeMouseMode(bool enabled);

    virtual bool RenderFrame(double deltaTime, double elapsedTime) = 0;

private:
    RunConfig                           m_config;
    std::unique_ptr<rhi::WSIPlatform>   m_wsiPlatform;
    std::unique_ptr<utils::IFileSystem> m_fileSystem;
    rhi::WSI                            m_wsi;
    bool                                m_runStarted = false;
};

}  // namespace spark::application

#ifdef __ANDROID__
#include <SDL3/SDL_main.h>
#define SPARK_APPLICATION_MAIN(UserMain)                                                                               \
    extern "C" int SDL_main(int argc, char* argv[])                                                                    \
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
