add_spark_application(spark_s07_scene main.cpp)
target_link_libraries(spark_s07_scene PRIVATE spark_render)

set(shader_dir "${PROJECT_SOURCE_DIR}/engine/render/shaders")
add_spark_shaders(spark_s07_scene
    CONFIG "${shader_dir}/default.cfg"
    SOURCES "${shader_dir}/default.slang"
    OUTPUTS default_VSMain.vert.spv default_PSMain.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s07_scene POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s07_scene>
        VERBATIM)
endif ()
