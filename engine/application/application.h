#pragma once

namespace spark::application {

}  // namespace spark::application

#ifdef __ANDROID__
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
