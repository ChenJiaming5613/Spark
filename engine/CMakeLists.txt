cmake_minimum_required(VERSION 3.22.1)

project("spark")

set(SDL_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/SDL")
if (NOT EXISTS "${SDL_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "SDL not found at: ${SDL_SOURCE_DIR}")
endif ()

add_subdirectory("${SDL_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/SDL" EXCLUDE_FROM_ALL)

if (ANDROID)
    add_library(${CMAKE_PROJECT_NAME} SHARED main.cpp)
elseif (WIN32)
    add_executable(${CMAKE_PROJECT_NAME} main.cpp)
endif ()

target_link_libraries(${CMAKE_PROJECT_NAME} SDL3::SDL3)
