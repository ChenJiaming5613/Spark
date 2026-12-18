add_spark_application(spark_s01_triangle main.cpp)

add_spark_shaders(spark_s01_triangle
    CONFIG shaders/triangle.cfg
    SOURCES shaders/triangle.slang
    OUTPUTS triangle_VSMain.vert.spv triangle_PSMain.frag.spv)
