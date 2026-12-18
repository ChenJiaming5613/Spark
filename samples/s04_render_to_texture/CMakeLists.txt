add_spark_application(spark_s04_render_to_texture main.cpp)

add_spark_shaders(spark_s04_render_to_texture
    CONFIG shaders/render_to_texture.cfg
    SOURCES shaders/triangle.slang shaders/composite.slang
    OUTPUTS triangle_VSMain.vert.spv triangle_PSMain.frag.spv composite_VSMain.vert.spv composite_PSMain.frag.spv)
