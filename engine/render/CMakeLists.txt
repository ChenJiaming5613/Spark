add_library(spark_render STATIC mesh.cpp renderer.cpp)
target_link_libraries(spark_render PUBLIC spark_scene spark_rhi PRIVATE spark_utils)
