add_spark_application(spark_s03_textured_quad main.cpp)

add_spark_shaders(spark_s03_textured_quad
    CONFIG shaders/textured_quad.cfg
    SOURCES shaders/textured_quad.slang
    OUTPUTS textured_quad_VSMain.vert.spv textured_quad_PSMain.frag.spv)
