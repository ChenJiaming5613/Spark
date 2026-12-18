#pragma once

#include "application_platform.h"
#include <functional>

struct SDL_Window;
union SDL_Event;

namespace spark::application {

// Private to the SDL platform and its ImGui adapter.
struct ApplicationPlatform::Impl
{
    SDL_Window*                           window          = nullptr;
    bool                                  initialized     = false;
    bool                                  resizeRequested = false;
    bool                                  relativeEnabled = false;
    bool                                  prefersTouch    = false;
    std::function<void(const SDL_Event&)> nativeCallback;
};

}  // namespace spark::application
