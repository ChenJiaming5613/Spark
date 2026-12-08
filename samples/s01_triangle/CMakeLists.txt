add_spark_application(spark_s01_triangle main.cpp)

add_spark_shaders(spark_s01_triangle
    CONFIG shaders/triangle.cfg
    SOURCES shaders/triangle.slang
    OUTPUTS triangle_VSMain.vert.spv triangle_PSMain.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s01_triangle POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s01_triangle>
        VERBATIM)
endif ()
