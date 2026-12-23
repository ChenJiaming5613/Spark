set(VULKAN_HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/Vulkan-Headers")
set(VOLK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/volk")
set(SPIRV_REFLECT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/SPIRV-Reflect")

if (NOT EXISTS "${VULKAN_HEADERS_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Vulkan-Headers not found at: ${VULKAN_HEADERS_DIR}")
endif ()
if (NOT EXISTS "${VOLK_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "volk not found at: ${VOLK_DIR}")
endif ()
if (NOT EXISTS "${SPIRV_REFLECT_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "SPIRV-Reflect not found at: ${SPIRV_REFLECT_DIR}")
endif ()

set(VULKAN_HEADERS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(VULKAN_HEADERS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(VOLK_PULL_IN_VULKAN OFF CACHE BOOL "" FORCE)
set(VOLK_INSTALL OFF CACHE BOOL "" FORCE)
set(SPIRV_REFLECT_EXECUTABLE OFF CACHE BOOL "" FORCE)
set(SPIRV_REFLECT_STATIC_LIB ON CACHE BOOL "" FORCE)
set(SPIRV_REFLECT_SHARED_LIB OFF CACHE BOOL "" FORCE)
set(SPIRV_REFLECT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SPIRV_REFLECT_INSTALL OFF CACHE BOOL "" FORCE)

add_subdirectory("${VULKAN_HEADERS_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/Vulkan-Headers" EXCLUDE_FROM_ALL)
add_subdirectory("${VOLK_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/volk" EXCLUDE_FROM_ALL)
add_subdirectory("${SPIRV_REFLECT_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/SPIRV-Reflect" EXCLUDE_FROM_ALL)

target_link_libraries(volk PUBLIC Vulkan::Headers)

add_library(spark_rhi STATIC
        vma.h
        vma.cpp
        buffer.h
        buffer.cpp
        wsi.h
        wsi.cpp
        context.h
        context.cpp
        device.h
        device.cpp
        semaphore.h
        semaphore.cpp
        command_pool.h
        command_pool.cpp
        command_buffer.h
        command_buffer.cpp
        graphics_pipeline.h
        graphics_pipeline.cpp
        image.h
        image.cpp
        sampler.h
        sampler.cpp
        descriptor_set.h
        descriptor_set.cpp
        descriptor_set_allocator.h
        descriptor_set_allocator.cpp
        render_pass.cpp
        render_pass.h
        shader_reflection.h
        shader_reflection.cpp
        fence.cpp
        fence.h
        gpu_profiler.h
        gpu_profiler.cpp
)

target_include_directories(spark_rhi PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

target_link_libraries(spark_rhi PUBLIC
        Vulkan::Headers
        volk::volk
        GPUOpen::VulkanMemoryAllocator
        spark_base
)

target_link_libraries(spark_rhi PRIVATE
        spirv-reflect-static
        spark_profiler
)
