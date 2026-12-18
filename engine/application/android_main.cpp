#include <SDL3/SDL_main.h>

extern "C" int SparkApplicationMain(int argc, char* argv[]);

// SDLActivity looks up this entry in each sample's shared library.
extern "C" SDLMAIN_DECLSPEC int SDLCALL SDL_main(int argc, char* argv[])
{
    return SparkApplicationMain(argc, argv);
}
