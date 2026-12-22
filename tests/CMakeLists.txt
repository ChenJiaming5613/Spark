set(CATCH_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CATCH_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATCH_BUILD_EXTRA_TESTS OFF CACHE BOOL "" FORCE)
set(CATCH_BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(CATCH_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)
set(CATCH_DEVELOPMENT_BUILD OFF CACHE BOOL "" FORCE)

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../third_party/catch2" "${CMAKE_CURRENT_BINARY_DIR}/catch2" EXCLUDE_FROM_ALL)

add_executable(spark_scene_tests transform_test.cpp scene_test.cpp scene_ecs_test.cpp)
target_link_libraries(spark_scene_tests PRIVATE spark_scene Catch2::Catch2WithMain)
add_test(NAME spark_scene_tests COMMAND spark_scene_tests)

add_executable(spark_camera_tests camera_test.cpp fly_camera_test.cpp)
target_link_libraries(spark_camera_tests PRIVATE spark_camera Catch2::Catch2WithMain)
add_test(NAME spark_camera_tests COMMAND spark_camera_tests)

add_executable(spark_event_tests
        event_manager_test.cpp
        event_manager_test_tu2.cpp
)
target_link_libraries(spark_event_tests PRIVATE spark_event Catch2::Catch2WithMain)
add_test(NAME spark_event_tests COMMAND spark_event_tests)

add_executable(spark_input_tests input_tracker_test.cpp input_regression_test.cpp)
target_link_libraries(spark_input_tests PRIVATE spark_input spark_camera_input Catch2::Catch2WithMain)
add_test(NAME spark_input_tests COMMAND spark_input_tests)

add_executable(spark_base_tests intrusive_test.cpp)
target_link_libraries(spark_base_tests PRIVATE spark_base Catch2::Catch2WithMain)
add_test(NAME spark_base_tests COMMAND spark_base_tests)

if (NOT SPARK_BUILD_APPLICATION)
    return()
endif ()

add_executable(spark_utils_tests file_test.cpp frame_clock_test.cpp)
target_link_libraries(spark_utils_tests PRIVATE spark_utils Catch2::Catch2WithMain)
add_test(NAME spark_utils_tests COMMAND spark_utils_tests)

set(asset_fixture_dir "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/asset/")
add_executable(spark_asset_tests asset_test.cpp)
target_link_libraries(spark_asset_tests PRIVATE spark_asset spark_utils Catch2::Catch2WithMain)
target_compile_definitions(spark_asset_tests PRIVATE SPARK_ASSET_FIXTURE_DIR="${asset_fixture_dir}")
add_test(NAME spark_asset_tests COMMAND spark_asset_tests)

add_executable(spark_rhi_tests context_test.cpp rhi_resource_test.cpp shader_reflection_test.cpp)
target_link_libraries(spark_rhi_tests PRIVATE spark_rhi Catch2::Catch2WithMain)
target_compile_definitions(spark_rhi_tests PRIVATE
        SPARK_TEST_SHADER_DIR="${CMAKE_BINARY_DIR}/samples/s01_triangle/compiled/shaders/"
        SPARK_TEST_ARRAY_SHADER_DIR="${CMAKE_CURRENT_BINARY_DIR}/compiled/shaders/"
        SPARK_TEST_FORWARD_SHADER_DIR="${CMAKE_BINARY_DIR}/samples/s08_gltf_scene/compiled/shaders/")
add_dependencies(spark_rhi_tests spark_s01_triangle_shaders spark_s08_gltf_scene_shaders)
add_spark_shaders(spark_rhi_tests
    CONFIG shaders/descriptor_arrays.cfg
    SOURCES shaders/descriptor_arrays.slang shaders/five_descriptors.slang shaders/multiple_sets.slang
    OUTPUTS descriptor_arrays_VSMain.vert.spv descriptor_arrays_PSMain.frag.spv
            five_descriptors_VSMain.vert.spv five_descriptors_PSMain.frag.spv
            multiple_sets_VSMain.vert.spv multiple_sets_PSMain.frag.spv)
add_test(NAME spark_rhi_tests COMMAND spark_rhi_tests)

add_executable(spark_render_tests mesh_test.cpp renderer_test.cpp)
target_link_libraries(spark_render_tests PRIVATE spark_render spark_asset spark_utils Catch2::Catch2WithMain)
target_compile_definitions(spark_render_tests PRIVATE
        SPARK_ASSET_FIXTURE_DIR="${asset_fixture_dir}"
        SPARK_TEST_RENDER_SHADER_DIR="${CMAKE_BINARY_DIR}/samples/s08_gltf_scene/compiled/"
        SPARK_TEST_PBR_SHADER_DIR="${CMAKE_CURRENT_BINARY_DIR}/compiled/shaders/")
add_dependencies(spark_render_tests spark_s08_gltf_scene_shaders)
add_spark_shaders(spark_render_tests
    CONFIG shaders/pbr_probe.cfg
    SOURCES shaders/pbr_probe.slang
            "${PROJECT_SOURCE_DIR}/engine/render/shaders/lighting/brdf.slang"
            "${PROJECT_SOURCE_DIR}/engine/render/shaders/postprocess/tonemapping.slang"
    OUTPUTS pbr_probe_VSMain.vert.spv pbr_probe_PSMain.frag.spv)
add_test(NAME spark_render_tests COMMAND spark_render_tests)

add_executable(spark_application_tests file_system_test.cpp imgui_platform_test.cpp)
target_link_libraries(spark_application_tests PRIVATE
        spark_application spark_application_imgui spark_editor spark_render Catch2::Catch2WithMain)

if (SPARK_HEADLESS)
    target_sources(spark_application_tests PRIVATE headless_test.cpp gltf_viewer_test.cpp)
    target_link_libraries(spark_application_tests PRIVATE spark_application_gltf_viewer)
    # Exercise the runtime file system without requiring the external Sponza checkout.
    add_custom_target(spark_viewer_test_assets
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${asset_fixture_dir}models" "$<TARGET_FILE_DIR:spark_application_tests>/models"
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${CMAKE_BINARY_DIR}/samples/s08_gltf_scene/compiled/shaders" "$<TARGET_FILE_DIR:spark_application_tests>/shaders"
        VERBATIM)
    add_dependencies(spark_viewer_test_assets spark_s08_gltf_scene_shaders)
    add_dependencies(spark_application_tests spark_viewer_test_assets)
endif ()
spark_deploy_application_runtime(spark_application_tests)
add_test(NAME spark_application_tests COMMAND spark_application_tests
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:spark_application_tests>")

add_executable(spark_render_graph_tests render_graph_test.cpp)
target_link_libraries(spark_render_graph_tests PRIVATE spark_render_graph Catch2::Catch2WithMain)
add_test(NAME spark_render_graph_tests COMMAND spark_render_graph_tests)

add_executable(spark_ui_widgets_tests ui_widgets_test.cpp)
target_link_libraries(spark_ui_widgets_tests PRIVATE spark_editor Catch2::Catch2WithMain)
add_test(NAME spark_ui_widgets_tests COMMAND spark_ui_widgets_tests)

add_executable(spark_render_graph_vulkan_tests render_graph_vulkan_test.cpp)
target_link_libraries(spark_render_graph_vulkan_tests PRIVATE spark_render_graph Catch2::Catch2WithMain)
target_compile_definitions(spark_render_graph_vulkan_tests PRIVATE
    SPARK_GRAPH_SHADER_DIR="${CMAKE_BINARY_DIR}/samples/s04_render_to_texture/compiled/shaders/"
    SPARK_GRAPH_DEPTH_PS="${CMAKE_CURRENT_BINARY_DIR}/compiled/shaders/graph_depth_PSMain.frag.spv")
add_dependencies(spark_render_graph_vulkan_tests spark_s04_render_to_texture_shaders)
add_test(NAME spark_render_graph_vulkan_tests COMMAND spark_render_graph_vulkan_tests)
add_spark_shaders(spark_render_graph_vulkan_tests
    CONFIG shaders/graph_depth.cfg
    SOURCES shaders/graph_depth.slang
    OUTPUTS graph_depth_PSMain.frag.spv)
