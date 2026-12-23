add_subdirectory(render_graph)

add_library(spark_render STATIC
        bc7_decoder.cpp
        geometry_gpu.cpp
        render_system.cpp
        render_scene.cpp
        passes/forward_lit_pass.cpp
)

target_link_libraries(spark_render
        PUBLIC
        spark_scene
        spark_rhi
        spark_render_graph
        PRIVATE
        spark_utils
        spark_profiler
        Vulkan::Headers
)
