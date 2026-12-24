add_library(vellumix_engine STATIC
    src/camera.cpp
    src/entity.cpp
    src/scene.cpp
    src/world.cpp
    src/components/transform.cpp
    src/light_clusters.cpp
    src/primitives.cpp
    src/scene_renderer.cpp
    src/shader_file.cpp
    src/sky_renderer.cpp
    src/tonemapper.cpp
    src/upload.cpp
    src/assets/model_data.cpp
    src/assets/fbx_loader.cpp
    src/assets/texture_data.cpp
    src/assets/dds_loader.cpp
    src/assets/stb_image.cpp
    src/script/script_registry.cpp
    src/script/script_runner.cpp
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
    shaders/fullscreen.vert
    shaders/tonemap.frag
    shaders/shadow_masked.frag
    shaders/sky_transmittance.frag
    shaders/sky_multiscatter.frag
    shaders/sky_view.frag
    shaders/sky_ambient.frag
    shaders/sky_noise.frag
    shaders/sky_environment.frag
    shaders/sky_downsample.frag
    shaders/sky_ibl.frag
    shaders/sky_clouds.frag
    shaders/sky_cloud_shadow.frag
    shaders/sky_composite.frag
)
