add_library(spark_profiler INTERFACE)
target_include_directories(spark_profiler INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/..")

if (SPARK_ENABLE_TRACY)
    set(TRACY_DIR "${PROJECT_SOURCE_DIR}/third_party/tracy")
    if (NOT EXISTS "${TRACY_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "Tracy submodule not found at: ${TRACY_DIR}")
    endif ()

    set(TRACY_ENABLE ON CACHE BOOL "Enable Tracy profiling" FORCE)
    set(TRACY_STATIC ON CACHE BOOL "Build Tracy as a static library" FORCE)
    set(TRACY_ON_DEMAND ${SPARK_TRACY_ON_DEMAND} CACHE BOOL "Enable Tracy on-demand profiling" FORCE)
    add_subdirectory("${TRACY_DIR}" "${PROJECT_BINARY_DIR}/third_party/tracy" EXCLUDE_FROM_ALL)

    target_link_libraries(spark_profiler INTERFACE TracyClient)
    target_compile_definitions(spark_profiler INTERFACE SPARK_ENABLE_TRACY=1)
else ()
    target_compile_definitions(spark_profiler INTERFACE SPARK_ENABLE_TRACY=0)
endif ()
