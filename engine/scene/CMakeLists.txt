add_library(spark_scene STATIC transform.cpp mesh_storage.cpp material_storage.cpp texture_storage.cpp scene_system.cpp scene.cpp)
target_link_libraries(spark_scene PUBLIC spark_base spark_glm flecs::flecs_static)
