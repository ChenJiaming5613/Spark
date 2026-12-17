add_library(spark_scene STATIC scene_components.cpp resource_storage.cpp scene_system.cpp scene.cpp)
target_link_libraries(spark_scene PUBLIC spark_base spark_math flecs::flecs_static)
