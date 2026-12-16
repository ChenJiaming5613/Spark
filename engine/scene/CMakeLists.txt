add_library(spark_scene STATIC transform.cpp transform_storage.cpp node.cpp scene.cpp)
target_link_libraries(spark_scene PUBLIC spark_base spark_glm flecs::flecs_static)
