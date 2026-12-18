add_spark_application(spark_s06_uniform_buffer main.cpp)

add_spark_shaders(spark_s06_uniform_buffer
    CONFIG shaders/textured_cube.cfg
    SOURCES shaders/textured_cube.slang
    OUTPUTS textured_cube_VSMain.vert.spv textured_cube_PSMain.frag.spv textured_cube_PSMain.srgb.frag.spv)
target_include_directories(spark_s06_uniform_buffer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/stb")

spark_stage_files(spark_s06_uniform_buffer . "${CMAKE_CURRENT_SOURCE_DIR}/texture.jpg")
