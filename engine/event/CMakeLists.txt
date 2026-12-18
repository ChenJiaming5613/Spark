add_library(spark_event STATIC
        event.h
        event_manager.h
        event_manager.cpp
        event_subscription.h
)

target_include_directories(spark_event PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
