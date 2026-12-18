add_library(spark_input STATIC
        input_types.h
        input_events.h
        input_state.h
        input_state.cpp
        input_filter.h
        input_tracker.h
        input_tracker.cpp
        virtual_joystick.h
        virtual_joystick.cpp
)

target_include_directories(spark_input PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(spark_input PUBLIC spark_event spark_math)
