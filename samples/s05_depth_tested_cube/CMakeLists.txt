add_spark_application(spark_s05_depth_tested_cube main.cpp)

add_spark_shaders(spark_s05_depth_tested_cube
    CONFIG shaders/depth_cube.cfg
    SOURCES shaders/depth_cube.slang
    OUTPUTS depth_cube_VSMain.vert.spv depth_cube_PSMain.frag.spv)
