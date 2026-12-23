add_library(vellumix_engine STATIC
    src/camera.cpp
    src/entity.cpp
    src/scene.cpp
    src/world.cpp
    src/components/transform.cpp
    src/primitives.cpp
    src/scene_renderer.cpp
    src/upload.cpp
    src/assets/model_data.cpp
    src/assets/fbx_loader.cpp
    src/assets/texture_data.cpp
    src/assets/dds_loader.cpp
    src/assets/stb_image.cpp
)
add_library(vellumix::engine ALIAS vellumix_engine)

target_include_directories(vellumix_engine
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(vellumix_engine
    PUBLIC vellumix::core vellumix::math vellumix::gpu vellumix::graph
    PRIVATE ufbx stb_image
)

vlx_compile_shaders(vellumix_engine
    shaders/static_mesh.vert
    shaders/static_mesh.frag
)
