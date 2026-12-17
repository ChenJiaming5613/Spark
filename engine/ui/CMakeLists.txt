set(IMGUI_DIR "${PROJECT_SOURCE_DIR}/third_party/imgui")
set(IMGUI_BACKENDS_DIR "${IMGUI_DIR}/backends")

if (NOT EXISTS "${IMGUI_DIR}/imgui.cpp" OR NOT EXISTS "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp" OR NOT EXISTS "${IMGUI_BACKENDS_DIR}/imgui_impl_vulkan.cpp")
    message(FATAL_ERROR "imgui submodule sources not found at: ${IMGUI_DIR}")
endif ()

add_library(spark_ui STATIC
        imgui_layer.h
        widgets/virtual_joystick.cpp
        widgets/virtual_joystick.h
        imgui_layer.cpp
        imgui_platform_sdl3.h
        imgui_platform_sdl3.cpp
        imgui_renderer.h
        imgui_renderer.cpp
        "${IMGUI_DIR}/imgui.cpp"
        "${IMGUI_DIR}/imgui_draw.cpp"
        "${IMGUI_DIR}/imgui_widgets.cpp"
        "${IMGUI_DIR}/imgui_tables.cpp"
        "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp"
        "${IMGUI_BACKENDS_DIR}/imgui_impl_vulkan.cpp"
)

# ImGui control API is public; backend headers and the SDL3/Vulkan backend
# include directories stay private.
target_include_directories(spark_ui PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${IMGUI_DIR}"
)
target_include_directories(spark_ui PRIVATE
        "${IMGUI_BACKENDS_DIR}"
)

# The Vulkan backend source is compiled inside spark_ui only.
target_compile_definitions(spark_ui PRIVATE IMGUI_IMPL_VULKAN_USE_VOLK)

target_link_libraries(spark_ui
        PUBLIC
        spark_rhi
        spark_event
        PRIVATE
        spark_application
        SDL3::SDL3
        Vulkan::Headers
        volk::volk
)

add_library(spark_ui_panels STATIC panels/camera_panel.cpp panels/camera_panel.h)
target_link_libraries(spark_ui_panels PUBLIC spark_ui spark_camera)
