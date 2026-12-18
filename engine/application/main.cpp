#if !SPARK_HEADLESS
#include <SDL3/SDL_main.h>
#endif

extern "C" int SparkApplicationMain(int argc, char* argv[]);

int main(int argc, char* argv[])
{
    return SparkApplicationMain(argc, argv);
}
