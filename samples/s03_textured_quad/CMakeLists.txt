add_spark_application(spark_s03_textured_quad main.cpp)

add_spark_shaders(spark_s03_textured_quad
    CONFIG shaders/textured_quad.cfg
    SOURCES shaders/textured_quad.slang
    OUTPUTS textured_quad_VSMain.vert.spv textured_quad_PSMain.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s03_textured_quad POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s03_textured_quad>
        VERBATIM)
endif ()
