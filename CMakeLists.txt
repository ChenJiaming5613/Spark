cmake_minimum_required(VERSION 3.30)

project(spark)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

# ShaderMake is a host tool; Slang is fetched once at configure time and shared by all targets.
set(SHADERMAKE_FIND_COMPILERS ON CACHE BOOL "")
set(SHADERMAKE_FIND_SLANG ON CACHE BOOL "")
set(SHADERMAKE_SLANG_VERSION "2026.22.1" CACHE STRING "")
set(SHADERMAKE_FIND_DXC OFF CACHE BOOL "")
set(SHADERMAKE_FIND_DXC_VK OFF CACHE BOOL "")
set(SHADERMAKE_FIND_FXC OFF CACHE BOOL "")
set(SHADERMAKE_TOOL ON CACHE BOOL "")

if (NOT TARGET ShaderMake)
    add_subdirectory(third_party/ShaderMake "${CMAKE_BINARY_DIR}/third_party/ShaderMake" EXCLUDE_FROM_ALL)
endif ()

add_subdirectory(engine)

if (WIN32 AND BUILD_TESTING)
    add_subdirectory(tests)
endif ()

add_subdirectory(samples/clear)
add_subdirectory(samples/triangle)
add_subdirectory(samples/sandbox)
