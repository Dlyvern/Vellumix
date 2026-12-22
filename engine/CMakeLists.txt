add_library(vellumix_engine STATIC
    src/camera.cpp
    src/entity.cpp
    src/scene.cpp
    src/world.cpp
    src/components/transform.cpp
)
add_library(vellumix::engine ALIAS vellumix_engine)

target_include_directories(vellumix_engine
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(vellumix_engine
    PUBLIC vellumix::core vellumix::math vellumix::gpu
)
