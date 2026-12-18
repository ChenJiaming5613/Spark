add_spark_application(spark_s02_indexed_quad main.cpp)

add_spark_shaders(spark_s02_indexed_quad
    CONFIG shaders/indexed_quad.cfg
    SOURCES shaders/indexed_quad.slang
    OUTPUTS indexed_quad_VSMain.vert.spv indexed_quad_PSMain.frag.spv)
