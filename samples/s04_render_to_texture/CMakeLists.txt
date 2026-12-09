add_spark_application(spark_s04_render_to_texture main.cpp)

add_spark_shaders(spark_s04_render_to_texture
    CONFIG shaders/render_to_texture.cfg
    SOURCES shaders/triangle.slang shaders/composite.slang
    OUTPUTS triangle_VSMain.vert.spv triangle_PSMain.frag.spv composite_VSMain.vert.spv composite_PSMain.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s04_render_to_texture POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s04_render_to_texture>
        VERBATIM)
endif ()
