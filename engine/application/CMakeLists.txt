set(SDL_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/SDL")
if (NOT EXISTS "${SDL_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "SDL not found at: ${SDL_SOURCE_DIR}")
endif ()

add_subdirectory("${SDL_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/SDL" EXCLUDE_FROM_ALL)

add_library(spark_application STATIC
        application.h
        application.cpp
        wsi_platform_sdl3.h
        wsi_platform_sdl3.cpp
        wsi_platform_headless.h
        file_system_sdl3.h
        file_system_sdl3.cpp
)

target_include_directories(spark_application PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

target_link_libraries(spark_application PUBLIC
        spark_rhi
        spark_utils
        SDL3::SDL3
        Vulkan::Headers
)