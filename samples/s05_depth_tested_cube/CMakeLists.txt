add_spark_application(spark_s05_depth_tested_cube main.cpp)

add_spark_shaders(spark_s05_depth_tested_cube
    CONFIG shaders/depth_cube.cfg
    SOURCES shaders/depth_cube.slang
    OUTPUTS depth_cube_VSMain.vert.spv depth_cube_PSMain.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s05_depth_tested_cube POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s05_depth_tested_cube>
        VERBATIM)
endif ()
target_include_directories(spark_s05_depth_tested_cube PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/glm")
