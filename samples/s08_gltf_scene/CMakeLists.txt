add_spark_application(spark_s08_gltf_scene main.cpp)
target_link_libraries(spark_s08_gltf_scene PRIVATE spark_render spark_asset)

set(shader_dir "${PROJECT_SOURCE_DIR}/engine/render/shaders")
add_spark_shaders(spark_s08_gltf_scene
    CONFIG "${shader_dir}/normal.cfg"
    SOURCES "${shader_dir}/default.slang" "${shader_dir}/normal.slang"
    OUTPUTS default_VSMain.vert.spv default_PSMain.frag.spv normal_VSMain.vert.spv normal_PSMain.frag.spv)

if (WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET spark_s08_gltf_scene POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:spark_s08_gltf_scene>
        VERBATIM)
endif ()

set(model "${CMAKE_CURRENT_SOURCE_DIR}/models/wedge.glb")
if (ANDROID)
    set(model_dir "${PROJECT_SOURCE_DIR}/android/app/build/generated/spark_s08_gltf_scene_assets/models")
else ()
    set(model_dir "$<TARGET_FILE_DIR:spark_s08_gltf_scene>/models")
endif ()
add_custom_target(spark_s08_models
    COMMAND ${CMAKE_COMMAND} -E make_directory "${model_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${model}" "${model_dir}/wedge.glb"
    DEPENDS "${model}"
    VERBATIM)
add_dependencies(spark_s08_gltf_scene spark_s08_models)
