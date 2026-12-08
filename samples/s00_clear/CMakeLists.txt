add_spark_application(spark_s00_clear main.cpp)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s00_clear POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s00_clear>
        VERBATIM)
endif ()
