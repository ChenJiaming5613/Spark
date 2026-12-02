#include "application/application.h"
#include "application/wsi_platform_sdl3.h"
// #include "application/wsi_platform_headless.h"
#include "rhi/wsi.h"

int SparkMain(int argc, char* argv[])
{
    (void)argc;
    (void)argv;

    spark::application::WSIPlatformSDL3 wsiPlatform;
    // spark::application::WSIPlatformHeadless wsiPlatform;
    wsiPlatform.Init("Spark Sandbox", 800, 600);

    spark::rhi::WSI wsi;
    wsi.SetWSIPlatform(&wsiPlatform);
    wsi.Init();

    return 0;
}

SPARK_APPLICATION_MAIN(SparkMain)
