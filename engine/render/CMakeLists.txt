add_subdirectory(render_graph)

add_library(spark_render STATIC
        geometry_gpu.cpp
        render_system.cpp
        render_scene.cpp
        ui/imgui_layer.cpp
        ui/widgets/virtual_joystick.cpp
        passes/forward_lit_pass.cpp
        passes/imgui_pass.cpp
        "${IMGUI_BACKENDS_DIR}/imgui_impl_vulkan.cpp"
)

target_link_libraries(spark_render
        PUBLIC
        spark_scene
        spark_rhi
        spark_render_graph
        spark_input
        spark_imgui
        PRIVATE
        spark_utils
        Vulkan::Headers
        volk::volk
)

# The Vulkan backend header and Volk stay private to spark_render.
target_include_directories(spark_render PRIVATE "${IMGUI_BACKENDS_DIR}")
target_compile_definitions(spark_render PRIVATE IMGUI_IMPL_VULKAN_USE_VOLK)

add_library(spark_render_panels STATIC ui/panels/camera_panel.cpp ui/panels/camera_panel.h)
target_link_libraries(spark_render_panels PUBLIC spark_render spark_camera)
