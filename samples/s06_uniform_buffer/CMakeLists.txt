add_spark_application(spark_s06_uniform_buffer main.cpp)

add_spark_shaders(spark_s06_uniform_buffer
    CONFIG shaders/textured_cube.cfg
    SOURCES shaders/textured_cube.slang
    OUTPUTS textured_cube_VSMain.vert.spv textured_cube_PSMain.frag.spv textured_cube_PSMain.srgb.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s06_uniform_buffer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s06_uniform_buffer>
        VERBATIM)
endif ()
target_include_directories(spark_s06_uniform_buffer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/glm")

target_include_directories(spark_s06_uniform_buffer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/stb")

if (ANDROID)
    set(texture_dir "${CMAKE_SOURCE_DIR}/android/app/build/generated/spark_s06_uniform_buffer_assets")
else ()
    set(texture_dir "$<TARGET_FILE_DIR:spark_s06_uniform_buffer>")
endif ()

add_custom_target(spark_s06_uniform_buffer_texture
    COMMAND ${CMAKE_COMMAND} -E make_directory "${texture_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/texture.jpg" "${texture_dir}/texture.jpg"
    VERBATIM)
add_dependencies(spark_s06_uniform_buffer spark_s06_uniform_buffer_texture)
