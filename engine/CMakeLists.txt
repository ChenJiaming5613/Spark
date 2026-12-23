add_subdirectory(base)
add_subdirectory(profiler)
add_subdirectory(rhi)

add_subdirectory(math)
add_subdirectory(event)
add_subdirectory(input)
add_subdirectory(camera)

set(FLECS_STATIC ON CACHE BOOL "Build the Flecs static library" FORCE)
set(FLECS_SHARED OFF CACHE BOOL "Build the Flecs shared library" FORCE)
set(FLECS_PIC ON CACHE BOOL "Build Flecs with position independent code" FORCE)
set(FLECS_TESTS OFF CACHE BOOL "Build Flecs tests" FORCE)
add_subdirectory("${PROJECT_SOURCE_DIR}/third_party/flecs" "${PROJECT_BINARY_DIR}/third_party/flecs" EXCLUDE_FROM_ALL)
add_subdirectory(scene)

if (SPARK_BUILD_APPLICATION)
    set(IMGUI_DIR "${PROJECT_SOURCE_DIR}/third_party/imgui")
    set(IMGUI_BACKENDS_DIR "${IMGUI_DIR}/backends")

    if (NOT EXISTS "${IMGUI_DIR}/imgui.cpp" OR NOT EXISTS "${IMGUI_BACKENDS_DIR}/imgui_impl_vulkan.cpp")
        message(FATAL_ERROR "imgui submodule sources not found at: ${IMGUI_DIR}")
    endif ()

    # Core Dear ImGui only. The official backends are compiled once by their
    # respective platform/render targets.
    add_library(spark_imgui STATIC
            "${IMGUI_DIR}/imgui.cpp"
            "${IMGUI_DIR}/imgui_draw.cpp"
            "${IMGUI_DIR}/imgui_widgets.cpp"
            "${IMGUI_DIR}/imgui_tables.cpp"
    )
    target_include_directories(spark_imgui PUBLIC "${IMGUI_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")

    add_subdirectory(utils)
    add_subdirectory(asset)
    add_subdirectory(application)
    add_subdirectory(render)
    add_subdirectory(editor)
endif ()

add_library(spark_engine INTERFACE)

target_link_libraries(spark_engine INTERFACE
    spark_rhi
    spark_base
    spark_profiler
)

if (SPARK_BUILD_APPLICATION)
    target_link_libraries(spark_engine INTERFACE
        spark_application
        spark_utils
    )
endif ()

function(add_spark_application target)
    if (ANDROID AND NOT SPARK_HEADLESS)
        add_library(${target} SHARED ${ARGN})
    elseif (ANDROID OR WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(${target} ${ARGN})
    else ()
        message(FATAL_ERROR "Unsupported platform for ${target}")
    endif ()

    target_link_libraries(${target} PRIVATE spark_engine spark_application_main)
    spark_deploy_application_runtime(${target})
endfunction()

function(add_spark_shaders target)
    cmake_parse_arguments(PARSE_ARGV 1 SHADER "ALL" "SUFFIX" "CONFIG;SOURCES;OUTPUTS")

    if (SHADER_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "add_spark_shaders(${target}): unexpected arguments: ${SHADER_UNPARSED_ARGUMENTS}")
    endif ()
    if (SHADER_KEYWORDS_MISSING_VALUES)
        message(FATAL_ERROR "add_spark_shaders(${target}): missing values for: ${SHADER_KEYWORDS_MISSING_VALUES}")
    endif ()
    if (NOT TARGET ${target})
        message(FATAL_ERROR "add_spark_shaders: target '${target}' does not exist")
    endif ()
    if (NOT SHADER_CONFIG)
        message(FATAL_ERROR "add_spark_shaders(${target}): CONFIG is required")
    endif ()
    if (NOT SHADER_SOURCES)
        message(FATAL_ERROR "add_spark_shaders(${target}): SOURCES is required")
    endif ()
    if (NOT SHADER_OUTPUTS)
        message(FATAL_ERROR "add_spark_shaders(${target}): OUTPUTS is required")
    endif ()
    if (SHADER_SUFFIX)
        set(shader_target "${target}_${SHADER_SUFFIX}_shaders")
    else ()
        set(shader_target "${target}_shaders")
    endif ()
    if (TARGET ${shader_target})
        message(FATAL_ERROR "add_spark_shaders(${target}): ${shader_target} already exists")
    endif ()
    if (NOT SHADERMAKE_PATH OR NOT SHADERMAKE_SLANG_PATH)
        message(FATAL_ERROR "add_spark_shaders(${target}): ShaderMake is not configured")
    endif ()

    if (IS_ABSOLUTE "${SHADER_CONFIG}")
        set(config "${SHADER_CONFIG}")
    else ()
        set(config "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_CONFIG}")
    endif ()

    set(sources)
    foreach (source IN LISTS SHADER_SOURCES)
        if (IS_ABSOLUTE "${source}")
            list(APPEND sources "${source}")
        else ()
            list(APPEND sources "${CMAKE_CURRENT_SOURCE_DIR}/${source}")
        endif ()
    endforeach ()

    set(shader_dir "${CMAKE_CURRENT_BINARY_DIR}/compiled/shaders")
    set(spv_files)
    foreach (output IN LISTS SHADER_OUTPUTS)
        if (IS_ABSOLUTE "${output}" OR "${output}" MATCHES "[/\\\\]")
            message(FATAL_ERROR "add_spark_shaders(${target}): OUTPUTS must be file names, got '${output}'")
        endif ()
        list(APPEND spv_files "${shader_dir}/${output}")
    endforeach ()

    add_custom_command(
        OUTPUT ${spv_files}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${shader_dir}"
        COMMAND "${SHADERMAKE_PATH}" -p SPIRV -b
                -c "${config}"
                -o "${shader_dir}"
                --compiler "${SHADERMAKE_SLANG_PATH}"
                --vulkanVersion 1.1 -m 6_0 --outputExt .spv
        DEPENDS ${sources} ${config} ShaderMake
        COMMENT "Compiling Slang shaders with ShaderMake for ${target}"
        VERBATIM)

    if (SHADER_ALL)
        add_custom_target(${shader_target} ALL DEPENDS ${spv_files})
    else ()
        add_custom_target(${shader_target} DEPENDS ${spv_files})
    endif ()
    add_dependencies(${target} ${shader_target})

    spark_stage_files(${target} shaders ${spv_files})
endfunction()

# Keep deployment up to date even when only a shader or texture changed.
function(spark_stage_files target subdir)
    if (ANDROID AND NOT SPARK_HEADLESS)
        set(root "${PROJECT_SOURCE_DIR}/android/app/build/generated/${target}_assets")
    else ()
        set(root "$<TARGET_FILE_DIR:${target}>")
    endif ()
    string(MD5 key "${subdir};${ARGN}")
    add_custom_target(${target}_stage_${key}
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${root}/${subdir}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${ARGN} "${root}/${subdir}/"
        DEPENDS ${ARGN}
        VERBATIM)
    add_dependencies(${target} ${target}_stage_${key})
endfunction()

# Stage only the resources declared by this sample. Configuration stays asset-independent.
function(add_spark_assets target)
    if (ANDROID AND NOT SPARK_HEADLESS)
        set(destination "${PROJECT_SOURCE_DIR}/android/app/build/generated/${target}_assets/assets")
    else ()
        set(destination "$<TARGET_FILE_DIR:${target}>/assets")
    endif ()
    foreach (path IN LISTS ARGN)
        if (IS_ABSOLUTE "${path}" OR path MATCHES "(^|/)\\.\\.(/|$)" OR path MATCHES "[:\\\\]" OR path STREQUAL "")
            message(FATAL_ERROR "Invalid asset path: ${path}")
        endif ()
        cmake_path(NORMAL_PATH path)
        if (path STREQUAL ".")
            message(FATAL_ERROR "Select a file or subdirectory under assets")
        endif ()
        string(MD5 key "${path}")
        add_custom_target(${target}_asset_${key}
            COMMAND "${CMAKE_COMMAND}" "-Droot=${PROJECT_SOURCE_DIR}/assets"
                    "-Dpath=${path}" "-Ddestination=${destination}"
                    -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/copy_asset.cmake"
            VERBATIM)
        add_dependencies(${target} ${target}_asset_${key})
    endforeach ()
endfunction()
