add_library(spark_camera STATIC camera.cpp perspective_camera.cpp fly_camera_controller.cpp)
target_include_directories(spark_camera PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(spark_camera PUBLIC spark_math)

add_library(spark_camera_input STATIC fly_camera_input.cpp fly_camera_input.h)
target_link_libraries(spark_camera_input PUBLIC spark_camera spark_event)
