set(IMGUI_DIR "${PROJECT_SOURCE_DIR}/third_party/imgui")
set(IMGUI_BACKENDS_DIR "${IMGUI_DIR}/backends")

if (NOT EXISTS "${IMGUI_DIR}/imgui.cpp" OR NOT EXISTS "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp" OR NOT EXISTS "${IMGUI_BACKENDS_DIR}/imgui_impl_vulkan.cpp")
    message(FATAL_ERROR "imgui submodule sources not found at: ${IMGUI_DIR}")
endif ()

add_library(spark_ui STATIC
        imgui_layer.h
        imgui_layer.cpp
        "${IMGUI_DIR}/imgui.cpp"
        "${IMGUI_DIR}/imgui_draw.cpp"
        "${IMGUI_DIR}/imgui_widgets.cpp"
        "${IMGUI_DIR}/imgui_tables.cpp"
        "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp"
        "${IMGUI_BACKENDS_DIR}/imgui_impl_vulkan.cpp"
)

target_include_directories(spark_ui PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${IMGUI_DIR}"
        "${IMGUI_BACKENDS_DIR}"
)

target_compile_definitions(spark_ui PUBLIC IMGUI_IMPL_VULKAN_USE_VOLK)

target_link_libraries(spark_ui PUBLIC
        spark_rhi
        SDL3::SDL3
        Vulkan::Headers
        volk::volk
)
