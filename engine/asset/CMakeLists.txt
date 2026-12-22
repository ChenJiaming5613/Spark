set(deps "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party")

add_library(spark_asset STATIC
    dds_loader.cpp
    gltf_importer.cpp
    "${deps}/mikktspace/mikktspace.c"
)
target_include_directories(spark_asset
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/.."
    PRIVATE "${deps}/cgltf" "${deps}/stb" "${deps}/mikktspace"
)
target_link_libraries(spark_asset PUBLIC spark_scene PRIVATE spark_utils)
