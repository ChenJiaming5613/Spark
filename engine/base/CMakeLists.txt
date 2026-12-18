set(SPDLOG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/spdlog")

if (NOT EXISTS "${SPDLOG_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "spdlog not found at: ${SPDLOG_DIR}")
endif ()

set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_TESTS_HO OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_EXAMPLE_HO OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_BENCH OFF CACHE BOOL "" FORCE)
set(SPDLOG_INSTALL OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_PIC ON CACHE BOOL "" FORCE)

add_subdirectory("${SPDLOG_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/spdlog" EXCLUDE_FROM_ALL)

add_library(spark_base STATIC
        intrusive.h
        hash.h
        log.h
        log.cpp
)

target_include_directories(spark_base PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

target_link_libraries(spark_base PUBLIC spdlog::spdlog)

if (ANDROID AND NOT SPARK_HEADLESS)
    target_compile_definitions(spark_base PRIVATE SPARK_LOG_ANDROID)
    target_link_libraries(spark_base PUBLIC log)
endif ()
