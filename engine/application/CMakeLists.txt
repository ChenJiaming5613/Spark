add_library(spark_application STATIC
        application.h
        application.cpp
        application_platform.h
        input_sdl3.h
        input_sdl3.cpp
        application_platform_sdl3.h
        application_platform_sdl3.cpp
        application_platform_headless.h
        application_platform_headless.cpp
        file_system_sdl3.h
        file_system_sdl3.cpp
        run_config.h
        run_config.cpp
)

target_include_directories(spark_application PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

target_link_libraries(spark_application PUBLIC
        spark_rhi
        spark_utils
        spark_math
        spark_event
        SDL3::SDL3
        Vulkan::Headers
)

# Optional UI platform bridge. Keeps the core application target free of
# ImGui/Render while owning the SDL3 backend and native input wiring.
add_library(spark_application_imgui STATIC
        imgui_platform.h
        imgui_platform.cpp
        imgui_platform_sdl3.h
        imgui_platform_sdl3.cpp
        "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp"
)
target_include_directories(spark_application_imgui PRIVATE "${IMGUI_BACKENDS_DIR}")
target_link_libraries(spark_application_imgui
        PUBLIC
        spark_application
        spark_render
        PRIVATE
        SDL3::SDL3
)
