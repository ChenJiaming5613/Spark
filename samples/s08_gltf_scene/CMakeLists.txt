add_spark_application(spark_s08_gltf_scene main.cpp)
target_link_libraries(spark_s08_gltf_scene PRIVATE spark_render spark_asset)

set(shader_dir "${PROJECT_SOURCE_DIR}/engine/render/shaders")
add_spark_shaders(spark_s08_gltf_scene
    CONFIG "${shader_dir}/scene.cfg"
    SOURCES "${shader_dir}/default.slang" "${shader_dir}/normal.slang" "${shader_dir}/unlit.slang"
    OUTPUTS default_VSMain.vert.spv default_PSMain.frag.spv normal_VSMain.vert.spv normal_PSMain.frag.spv
            unlit_VSMain.vert.spv unlit_PSMain.frag.spv unlit_PSMain.srgb.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s08_gltf_scene POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s08_gltf_scene>
        VERBATIM)
endif ()

add_spark_assets(spark_s08_gltf_scene glTF-Sample-Assets/Models/DamagedHelmet)
