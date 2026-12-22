add_subdirectory(render_graph)

add_library(spark_render STATIC
        bc7_decoder.cpp
        geometry_gpu.cpp
        render_system.cpp
        render_scene.cpp
        ui/imgui_layer.cpp
        ui/widgets/widget.cpp
        ui/widgets/widget_manager.cpp
        ui/widgets/scene_hierarchy_widget.cpp
        ui/widgets/console_widget.cpp
        ui/widgets/camera_inspector_widget.cpp
        ui/widgets/light_inspector_widget.cpp
        ui/widgets/virtual_joystick_widget.cpp
        passes/forward_lit_pass.cpp
        passes/imgui_pass.cpp
        "${IMGUI_BACKENDS_DIR}/imgui_impl_vulkan.cpp"
)

target_link_libraries(spark_render
        PUBLIC
        spark_scene
        spark_camera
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
