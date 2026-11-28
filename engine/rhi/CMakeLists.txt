set(VULKAN_HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/Vulkan-Headers")
set(VOLK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/volk")
set(VK_BOOTSTRAP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/vk-bootstrap")

if(NOT EXISTS "${VULKAN_HEADERS_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Vulkan-Headers not found at: ${VULKAN_HEADERS_DIR}")
endif()
if(NOT EXISTS "${VOLK_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "volk not found at: ${VOLK_DIR}")
endif()
if(NOT EXISTS "${VK_BOOTSTRAP_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "vk-bootstrap not found at: ${VK_BOOTSTRAP_DIR}")
endif()

set(VULKAN_HEADERS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(VULKAN_HEADERS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(VOLK_PULL_IN_VULKAN OFF CACHE BOOL "" FORCE)
set(VOLK_INSTALL OFF CACHE BOOL "" FORCE)
set(VK_BOOTSTRAP_TEST OFF CACHE BOOL "" FORCE)
set(VK_BOOTSTRAP_INSTALL OFF CACHE BOOL "" FORCE)
set(VK_BOOTSTRAP_POSITION_INDEPENDENT_CODE ON CACHE BOOL "" FORCE)

add_subdirectory("${VULKAN_HEADERS_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/Vulkan-Headers" EXCLUDE_FROM_ALL)
add_subdirectory("${VOLK_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/volk" EXCLUDE_FROM_ALL)

target_link_libraries(volk PUBLIC Vulkan::Headers)

add_subdirectory("${VK_BOOTSTRAP_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/vk-bootstrap" EXCLUDE_FROM_ALL)

add_library(spark_rhi STATIC
    rhi.h
    vulkan/vk_common.h
    vulkan/vk_conversion.h
    vulkan/vk_device.h
    vulkan/vk_device.cpp
    vulkan/vk_commandlist.h
    vulkan/vk_commandlist.cpp
    vulkan/vk_texture.h
    vulkan/vk_texture.cpp
    vulkan/vk_fence.h
    vulkan/vk_fence.cpp
    vulkan/vk_swapchain.h
    vulkan/vk_swapchain.cpp
    vulkan/vk_context.h
    vulkan/vk_context.cpp
)

target_include_directories(spark_rhi PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(spark_rhi PUBLIC
    Vulkan::Headers
    volk::volk
    vk-bootstrap::vk-bootstrap
)
