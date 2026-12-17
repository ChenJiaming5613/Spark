add_library(spark_event STATIC
        event.h
        event_manager.h
        event_manager.cpp
        event_subscription.h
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

target_include_directories(spark_event PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(spark_event PUBLIC spark_math)
