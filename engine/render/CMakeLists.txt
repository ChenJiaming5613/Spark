add_library(spark_render STATIC geometry_gpu.cpp render_system.cpp render_scene.cpp)
target_link_libraries(spark_render PUBLIC spark_scene spark_rhi PRIVATE spark_utils)
