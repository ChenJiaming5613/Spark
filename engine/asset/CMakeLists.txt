set(deps "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party")

add_library(spark_asset STATIC
    gltf_importer.cpp
)
target_include_directories(spark_asset
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/.." "${deps}/glm"
    PRIVATE "${deps}/cgltf" "${deps}/stb"
)
target_link_libraries(spark_asset PUBLIC spark_scene PRIVATE spark_utils)
