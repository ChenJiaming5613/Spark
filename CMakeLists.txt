cmake_minimum_required(VERSION 3.22.1)

project(spark)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

add_subdirectory(engine)

if (WIN32 AND BUILD_TESTING)
    add_subdirectory(tests)
endif ()

add_subdirectory(samples/clear)
add_subdirectory(samples/sandbox)
