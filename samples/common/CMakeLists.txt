add_library(spark_samples_common STATIC
        fly_camera_input.h
        fly_camera_input.cpp
        ui_integration.h
        ui_integration.cpp
)

target_include_directories(spark_samples_common PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(spark_samples_common
        PUBLIC
        spark_event
        spark_camera
        spark_application
        spark_ui
        SDL3::SDL3
)
