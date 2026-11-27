add_subdirectory(utils)
add_subdirectory(rhi)
add_subdirectory(application)

add_library(spark_engine INTERFACE)

target_link_libraries(spark_engine INTERFACE
    spark_application
    spark_rhi
    spark_utils
)

function(add_spark_application target)
    if (ANDROID)
        add_library(${target} SHARED ${ARGN})
    elseif (WIN32)
        add_executable(${target} ${ARGN})
    else ()
        message(FATAL_ERROR "Unsupported platform for ${target}")
    endif ()

    target_link_libraries(${target} PRIVATE spark_engine)
endfunction()
