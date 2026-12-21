add_spark_application(spark_s07_scene main.cpp)
target_link_libraries(spark_s07_scene PRIVATE spark_render)

add_spark_shaders(spark_s07_scene
    CONFIG shaders/default.cfg
    SOURCES shaders/default.slang
    OUTPUTS default_VSMain.vert.spv default_PSMain.frag.spv)
