cmake_minimum_required(VERSION 3.30)

project(spark)

# Each Android product flavor passes a distinct SPARK_ANDROID_FLAVOR value so AGP
# places them in separate .cxx directories. Without this, parallel clean/configure
# tasks race on CMakeConfigureLog.yaml and other shared files.
if (SPARK_ANDROID_FLAVOR)
    message(STATUS "Spark Android flavor: ${SPARK_ANDROID_FLAVOR}")
endif ()

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

option(SPARK_BUILD_APPLICATION "Build the application layer, samples and tests" ON)

option(SPARK_HEADLESS "Build offscreen command-line applications without SDL3" OFF)

option(SPARK_ENABLE_TRACY "Enable Tracy profiler instrumentation" OFF)
option(SPARK_TRACY_ON_DEMAND "Collect Tracy data only while a profiler client is connected" OFF)

if (SPARK_BUILD_APPLICATION)
    # ShaderMake is a host tool; Slang is fetched once at configure time and shared by all targets.
    set(SHADERMAKE_FIND_COMPILERS ON CACHE BOOL "")
    # Prefer slangc from the locally installed Vulkan SDK instead of downloading Slang.
    # VULKAN_SDK is set by the SDK installer, so no absolute path is baked into the repo.
    # NO_CMAKE_FIND_ROOT_PATH is required for Android cross-compilation: slangc runs on the host.
    option(SPARK_USE_LOCAL_SLANGC "Use slangc from the local Vulkan SDK instead of downloading Slang" ON)
    if (SPARK_USE_LOCAL_SLANGC)
        find_program(SPARK_LOCAL_SLANGC
                NAMES slangc
                HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin"
                NO_CMAKE_FIND_ROOT_PATH
                REQUIRED)
        set(SHADERMAKE_SLANG_PATH "${SPARK_LOCAL_SLANGC}" CACHE FILEPATH "" FORCE)
        set(SHADERMAKE_FIND_SLANG OFF CACHE BOOL "" FORCE)
    else ()
        set(SHADERMAKE_FIND_SLANG ON CACHE BOOL "" FORCE)
    endif ()
    set(SHADERMAKE_SLANG_VERSION "2026.22.1" CACHE STRING "")
    set(SHADERMAKE_FIND_DXC OFF CACHE BOOL "")
    set(SHADERMAKE_FIND_DXC_VK OFF CACHE BOOL "")
    set(SHADERMAKE_FIND_FXC OFF CACHE BOOL "")
    set(SHADERMAKE_TOOL ON CACHE BOOL "")

    if (NOT TARGET ShaderMake)
        add_subdirectory(third_party/ShaderMake "${CMAKE_BINARY_DIR}/third_party/ShaderMake" EXCLUDE_FROM_ALL)
    endif ()
endif ()

add_subdirectory(third_party/vma "${CMAKE_BINARY_DIR}/third_party/vma" EXCLUDE_FROM_ALL)

add_subdirectory(engine)

if (SPARK_BUILD_APPLICATION)
    add_subdirectory(samples/s00_clear)
    add_subdirectory(samples/s01_triangle)
    add_subdirectory(samples/s02_indexed_quad)
    add_subdirectory(samples/s03_textured_quad)
    add_subdirectory(samples/s04_render_to_texture)
    add_subdirectory(samples/s05_depth_tested_cube)
    add_subdirectory(samples/s06_uniform_buffer)
    add_subdirectory(samples/s07_scene)
    add_subdirectory(samples/s08_gltf_scene)
    add_subdirectory(samples/sandbox)
endif ()

if (BUILD_TESTING AND (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT SPARK_BUILD_APPLICATION))
    add_subdirectory(tests)
endif ()
