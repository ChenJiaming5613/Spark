add_library(spark_application STATIC application.cpp)
target_include_directories(spark_application PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(spark_application PUBLIC spark_rhi spark_utils spark_math spark_event spark_input spark_profiler Vulkan::Headers)
target_compile_definitions(spark_application PRIVATE SPARK_HEADLESS=$<BOOL:${SPARK_HEADLESS}>)

add_library(spark_application_imgui STATIC)
target_link_libraries(spark_application_imgui PUBLIC spark_application PRIVATE spark_imgui)

if (SPARK_HEADLESS)
    target_sources(spark_application PRIVATE
        application_platform_headless.cpp file_system_headless.cpp headless_options.cpp)
    target_sources(spark_application_imgui PRIVATE imgui_platform_headless.cpp)
else ()
    set(SDL_SOURCE_DIR "${PROJECT_SOURCE_DIR}/third_party/SDL")
    if (NOT EXISTS "${SDL_SOURCE_DIR}/CMakeLists.txt" OR NOT EXISTS "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp")
        message(FATAL_ERROR "Window builds require SDL3 and the Dear ImGui SDL3 backend")
    endif ()
    add_subdirectory("${SDL_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/SDL" EXCLUDE_FROM_ALL)
    target_sources(spark_application PRIVATE application_platform_sdl3.cpp input_sdl3.cpp file_system_sdl3.cpp)
    target_link_libraries(spark_application PRIVATE SDL3::SDL3)
    target_sources(spark_application_imgui PRIVATE imgui_platform_sdl3.cpp "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp")
    target_include_directories(spark_application_imgui PRIVATE "${IMGUI_BACKENDS_DIR}")
    target_link_libraries(spark_application_imgui PRIVATE SDL3::SDL3)
endif ()

add_library(spark_application_main OBJECT main.cpp)
target_compile_definitions(spark_application_main PRIVATE SPARK_HEADLESS=$<BOOL:${SPARK_HEADLESS}>)
if (NOT SPARK_HEADLESS)
    target_link_libraries(spark_application_main PRIVATE SDL3::SDL3)
endif ()

function(spark_deploy_application_runtime target)
    if (WIN32 AND NOT SPARK_HEADLESS AND TARGET SDL3::SDL3-shared)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:SDL3::SDL3-shared>" "$<TARGET_FILE_DIR:${target}>"
            VERBATIM)
    endif ()
endfunction()

add_library(spark_application_gltf_viewer STATIC gltf_viewer_application.cpp)
target_link_libraries(spark_application_gltf_viewer
    PUBLIC spark_application spark_scene spark_camera_input spark_render spark_editor
    PRIVATE spark_asset spark_application_imgui)

function(add_spark_gltf_viewer target)
    add_spark_application(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE spark_application_gltf_viewer)
    set(shader_dir "${PROJECT_SOURCE_DIR}/engine/render/shaders")
    set(editor_shader_dir "${PROJECT_SOURCE_DIR}/engine/editor/shaders")
    add_spark_shaders(${target}
        CONFIG "${shader_dir}/scene.cfg"
        SOURCES "${shader_dir}/forward.slang" "${shader_dir}/common/transform.slang"
                "${shader_dir}/material/surface.slang" "${shader_dir}/lighting/brdf.slang"
                "${shader_dir}/lighting/lighting.slang" "${shader_dir}/postprocess/tonemapping.slang"
        OUTPUTS forward_VSMain.vert.spv forward_PSMain.frag.spv forward_PSMain.srgb.frag.spv)
    add_spark_shaders(${target}
        SUFFIX editor
        CONFIG "${editor_shader_dir}/imgui.cfg"
        SOURCES "${editor_shader_dir}/imgui_srgb.slang"
        OUTPUTS imgui_srgb.vert.spv imgui_srgb.frag.spv)
    add_dependencies(${target}_shaders ${target}_editor_shaders)
endfunction()
