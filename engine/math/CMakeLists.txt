add_library(spark_math INTERFACE)
target_include_directories(spark_math INTERFACE
        "${PROJECT_SOURCE_DIR}/third_party/glm"
        "${CMAKE_CURRENT_SOURCE_DIR}/..")
