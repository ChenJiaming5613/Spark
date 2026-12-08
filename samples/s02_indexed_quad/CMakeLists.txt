add_spark_application(spark_s02_indexed_quad main.cpp)

add_spark_shaders(spark_s02_indexed_quad
    CONFIG shaders/indexed_quad.cfg
    SOURCES shaders/indexed_quad.slang
    OUTPUTS indexed_quad_VSMain.vert.spv indexed_quad_PSMain.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s02_indexed_quad POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s02_indexed_quad>
        VERBATIM)
endif ()
