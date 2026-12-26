add_library(vellumix_engine STATIC
    src/ambient_occlusion.cpp
    src/auto_exposure.cpp
    src/bloom.cpp
    src/camera.cpp
    src/entity.cpp
    src/geometry_buffer.cpp
    src/model_loader.cpp
    src/scene.cpp
    src/scene_file.cpp
    src/world.cpp
    src/components/transform.cpp
    src/draw_counters.cpp
    src/draw_list.cpp
    src/gpu_draw_list.cpp
    src/light_clusters.cpp
    src/primitives.cpp
    src/probe_cache.cpp
    src/probe_grid.cpp
    src/probe_grids.cpp
    src/probe_readback.cpp
    src/probe_renderer.cpp
    src/render_scene.cpp
    src/scene_renderer.cpp
    src/scene_table.cpp
    src/shadow_renderer.cpp
    src/sky_renderer.cpp
    src/tonemapper.cpp
    src/upload.cpp
    src/assets/asset_database.cpp
    src/assets/asset_id.cpp
    src/assets/asset_meta.cpp
    src/assets/model_data.cpp
    src/assets/fbx_loader.cpp
    src/assets/mesh_optimizer.cpp
    src/assets/shared_corners.cpp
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
    PRIVATE ufbx stb_image nlohmann_json::nlohmann_json meshoptimizer
)

vlx_compile_shaders(vellumix_engine
    shaders/static_mesh.vert
    shaders/static_mesh.frag
    shaders/cull.comp
    shaders/draw_commands.comp
    shaders/fullscreen.vert
    shaders/tonemap.frag
    shaders/fxaa.frag
    shaders/exposure_meter.frag
    shaders/ambient_occlusion_depth.frag
    shaders/ambient_occlusion.frag
    shaders/ambient_occlusion_blur.frag
    shaders/bloom_downsample.frag
    shaders/bloom_upsample.frag
    shaders/shadow_masked.frag
    shaders/probe_look.frag
    shaders/probe_tile.vert
    shaders/probe_store.frag
    shaders/probe_restore.frag
    shaders/probe_distance.frag
    shaders/probe_relight.frag
    shaders/probe_irradiance.frag
    shaders/probe_reflection.frag
    shaders/probe_ball.vert
    shaders/probe_ball.frag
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
