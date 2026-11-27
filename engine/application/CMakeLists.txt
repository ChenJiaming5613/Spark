set(SDL_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/SDL")
if (NOT EXISTS "${SDL_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "SDL not found at: ${SDL_SOURCE_DIR}")
endif ()

add_subdirectory("${SDL_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/SDL" EXCLUDE_FROM_ALL)

add_library(spark_application STATIC
        application.h
        application.cpp
)

target_link_libraries(spark_application SDL3::SDL3)