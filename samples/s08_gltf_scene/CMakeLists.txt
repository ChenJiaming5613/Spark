add_spark_application(spark_s08_gltf_scene main.cpp)
target_link_libraries(spark_s08_gltf_scene PRIVATE
        spark_render
        spark_render_panels
        spark_asset
        spark_camera_input
        spark_application_imgui
)

set(shader_dir "${PROJECT_SOURCE_DIR}/engine/render/shaders")
add_spark_shaders(spark_s08_gltf_scene
    CONFIG "${shader_dir}/scene.cfg"
    SOURCES "${shader_dir}/forward.slang" "${shader_dir}/common/transform.slang"
            "${shader_dir}/material/surface.slang" "${shader_dir}/lighting/brdf.slang"
            "${shader_dir}/lighting/lighting.slang" "${shader_dir}/postprocess/tonemapping.slang"
    OUTPUTS forward_VSMain.vert.spv forward_PSMain.frag.spv forward_PSMain.srgb.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s08_gltf_scene POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s08_gltf_scene>
        VERBATIM)
endif ()

add_spark_assets(spark_s08_gltf_scene glTF-Sample-Assets/Models/Sponza)
