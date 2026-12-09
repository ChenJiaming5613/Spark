set(JSON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/json")
if (NOT EXISTS "${JSON_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "nlohmann/json not found at: ${JSON_DIR}")
endif ()
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
add_subdirectory("${JSON_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/json" EXCLUDE_FROM_ALL)

set(SDL_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/SDL")
if (NOT EXISTS "${SDL_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "SDL not found at: ${SDL_SOURCE_DIR}")
endif ()
add_subdirectory("${SDL_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/SDL" EXCLUDE_FROM_ALL)

add_library(spark_utils STATIC
        event.h
        event.cpp
        file.h
        file.cpp
        json_helpers.h
        json_helpers.cpp
        png_writer.h
        png_writer.cpp
        frame_clock.h
        frame_clock.cpp
)

target_include_directories(spark_utils PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_include_directories(spark_utils PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/stb")

target_link_libraries(spark_utils
        PUBLIC
        nlohmann_json::nlohmann_json
        PRIVATE
        spark_base
)
