#pragma once
#include <cstdint>
#include <functional>
#include <memory>

namespace spark::application {

struct WindowDesc
{
    const char* title        = "Spark";
    uint32_t    width        = 640;
    uint32_t    height       = 480;
    bool        enableVulkan = true;
};

enum class EventType
{
    eQuit,
    eWindowResized,
};

struct Event
{
    EventType type   = EventType::eQuit;
    uint32_t  width  = 0;
    uint32_t  height = 0;
};

class IWindow
{
public:
    virtual ~IWindow() = default;

    virtual void* CreateVulkanSurface(void* instance) = 0;
    virtual void* GetNativeHandle() const             = 0;

    virtual void GetSize(uint32_t& width, uint32_t& height) const = 0;
};

using WindowHandle = std::shared_ptr<IWindow>;

void         Initialize();
void         Shutdown();
WindowHandle CreateWindow(const WindowDesc& desc);
void         PollEvents(const std::function<void(const Event&)>& handler);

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
