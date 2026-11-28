#pragma once

#include <rhi/window.h>

namespace spark::application {

struct WindowDesc
{
    const char* title        = "Spark";
    uint32_t    width        = 640;
    uint32_t    height       = 480;
    bool        enableVulkan = true;
};

void               Initialize();
void               Shutdown();
rhi::WindowHandle  CreateAppWindow(const WindowDesc& desc);
void               PollEvents(const rhi::WindowHandle& window, IEventDispatcher& dispatcher);

}  // namespace spark::application

#if defined(__ANDROID__)
#include <SDL3/SDL_main.h>
#define SPARK_APPLICATION_MAIN(UserMain)                                                                               \
    extern "C" int SDL_main(int argc, char* argv[])                                                                    \
    {                                                                                                                  \
        return (UserMain)(argc, argv);                                                                                 \
    }
#else
#define SPARK_APPLICATION_MAIN(UserMain)                                                                               \
    int main(int argc, char* argv[])                                                                                   \
    {                                                                                                                  \
        return (UserMain)(argc, argv);                                                                                 \
    }
#endif
