set(SDL_SOURCE_DIR "${PROJECT_SOURCE_DIR}/third_party/SDL")
if (NOT EXISTS "${SDL_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "SDL not found at: ${SDL_SOURCE_DIR}")
endif ()
add_subdirectory("${SDL_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/SDL" EXCLUDE_FROM_ALL)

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

target_link_libraries(spark_application
        PUBLIC
        spark_rhi
        spark_utils
        spark_math
        spark_event
        Vulkan::Headers
        PRIVATE
        SDL3::SDL3
)

# Optional UI platform bridge. Keeps the core application target free of
# ImGui/Render while owning the SDL3 backend and native input wiring.
if (NOT EXISTS "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp")
    message(FATAL_ERROR "Missing Dear ImGui SDL3 backend in ${IMGUI_BACKENDS_DIR}")
endif ()
add_library(spark_application_imgui STATIC
        imgui_platform_sdl3.h
        imgui_platform_sdl3.cpp
        "${IMGUI_BACKENDS_DIR}/imgui_impl_sdl3.cpp"
)
target_include_directories(spark_application_imgui PRIVATE "${IMGUI_BACKENDS_DIR}")
target_link_libraries(spark_application_imgui
        PUBLIC
        spark_application
        PRIVATE
        spark_imgui
        SDL3::SDL3
)

if (ANDROID)
    add_library(spark_android_main OBJECT android_main.cpp)
    target_link_libraries(spark_android_main PRIVATE SDL3::SDL3)
endif ()

function(spark_deploy_application_runtime target)
    if (WIN32 AND TARGET SDL3::SDL3-shared)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:SDL3::SDL3-shared>" "$<TARGET_FILE_DIR:${target}>"
            VERBATIM)
    endif ()
endfunction()

function(spark_add_application_tests target)
    add_library(spark_application_tests OBJECT
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/tests/file_system_sdl3_test.cpp")
    target_link_libraries(spark_application_tests PRIVATE spark_application SDL3::SDL3 Catch2::Catch2)
    target_sources(${target} PRIVATE
        $<TARGET_OBJECTS:spark_application_tests>
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/tests/imgui_platform_test.cpp")
endfunction()
