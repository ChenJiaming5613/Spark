add_library(spark_editor STATIC
        imgui_layer.cpp
        imgui_pass.cpp
        widgets/widget.cpp
        widgets/widget_manager.cpp
        widgets/scene_hierarchy_widget.cpp
        widgets/console_widget.cpp
        widgets/camera_inspector_widget.cpp
        widgets/light_inspector_widget.cpp
        widgets/scene_viewport_widget.cpp
        widgets/virtual_joystick_widget.cpp
        "${IMGUI_BACKENDS_DIR}/imgui_impl_vulkan.cpp"
)

target_link_libraries(spark_editor
        PUBLIC
        spark_render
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

# The Vulkan backend header and Volk stay private to spark_editor.
target_include_directories(spark_editor PRIVATE "${IMGUI_BACKENDS_DIR}")
target_compile_definitions(spark_editor PRIVATE IMGUI_IMPL_VULKAN_USE_VOLK)
