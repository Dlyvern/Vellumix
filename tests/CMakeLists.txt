set(gpu_dir ${PROJECT_SOURCE_DIR}/src/gpu)
set(engine_dir ${PROJECT_SOURCE_DIR}/engine)
set(editor_dir ${PROJECT_SOURCE_DIR}/editor)
set(game_dir ${PROJECT_SOURCE_DIR}/game)
set(ui_dir ${PROJECT_SOURCE_DIR}/ui)

add_executable(vellumix_tests
    main.cpp
    scene_tests.cpp
    math_tests.cpp
    asset_tests.cpp
    build_errors_tests.cpp
    draw_items_tests.cpp
    events_tests.cpp
    input_tests.cpp
    history_tests.cpp
    file_tests.cpp
    game_build_tests.cpp
    game_icon_tests.cpp
    game_library_tests.cpp
    game_pack_tests.cpp
    image_tests.cpp
    import_tests.cpp
    log_tests.cpp
    material_tests.cpp
    material_editor_tests.cpp
    material_look_tests.cpp
    material_textures_tests.cpp
    new_script_tests.cpp
    physics_tests.cpp
    picture_tests.cpp
    pipeline_file_tests.cpp
    pipeline_progress_tests.cpp
    pipeline_tests.cpp
    probe_file_tests.cpp
    probe_fill_tests.cpp
    probe_light_tests.cpp
    probe_storage_tests.cpp
    probe_tests.cpp
    process_tests.cpp
    project_scripts_tests.cpp
    scene_cells_tests.cpp
    scene_shader_tests.cpp
    scene_tree_tests.cpp
    settings_tests.cpp
    shader_tests.cpp
    streaming_tests.cpp
    texture_streaming_tests.cpp
    texture_document_tests.cpp
    texture_tests.cpp
    ui_tests.cpp
    work_queue_tests.cpp
    world_cells_tests.cpp
    world_map_tests.cpp
    ${engine_dir}/src/box_values.cpp
    ${engine_dir}/src/camera.cpp
    ${engine_dir}/src/cell_place.cpp
    ${engine_dir}/src/draw_items.cpp
    ${engine_dir}/src/draw_list.cpp
    ${engine_dir}/src/entity.cpp
    ${engine_dir}/src/game_libraries.cpp
    ${engine_dir}/src/game_pack.cpp
    ${engine_dir}/src/game_packer.cpp
    ${engine_dir}/src/json_number.cpp
    ${engine_dir}/src/map_tile.cpp
    ${engine_dir}/src/material_look.cpp
    ${engine_dir}/src/material_textures.cpp
    ${engine_dir}/src/model_import.cpp
    ${engine_dir}/src/model_importer.cpp
    ${engine_dir}/src/model_reader.cpp
    ${engine_dir}/src/model_settings.cpp
    ${engine_dir}/src/object_json.cpp
    ${engine_dir}/src/physics_runner.cpp
    ${engine_dir}/src/pipeline_progress.cpp
    ${engine_dir}/src/probe_block.cpp
    ${engine_dir}/src/probe_cache.cpp
    ${engine_dir}/src/probe_file.cpp
    ${engine_dir}/src/probe_fill.cpp
    ${engine_dir}/src/probe_fill_result.cpp
    ${engine_dir}/src/probe_grid.cpp
    ${engine_dir}/src/probe_grids.cpp
    ${engine_dir}/src/probe_index.cpp
    ${engine_dir}/src/probe_light.cpp
    ${engine_dir}/src/probe_loader.cpp
    ${engine_dir}/src/probe_photo.cpp
    ${engine_dir}/src/probe_placement.cpp
    ${engine_dir}/src/probe_storage.cpp
    ${engine_dir}/src/probe_tour.cpp
    ${engine_dir}/src/probe_writer.cpp
    ${engine_dir}/src/program_pipelines.cpp
    ${engine_dir}/src/saved_light.cpp
    ${engine_dir}/src/scene.cpp
    ${engine_dir}/src/scene_cells.cpp
    ${engine_dir}/src/scene_folder.cpp
    ${engine_dir}/src/scene_look.cpp
    ${engine_dir}/src/scene_objects.cpp
    ${engine_dir}/src/scene_programs.cpp
    ${engine_dir}/src/scene_writer.cpp
    ${engine_dir}/src/simulation.cpp
    ${engine_dir}/src/texture_levels.cpp
    ${engine_dir}/src/texture_needs.cpp
    ${engine_dir}/src/texture_viewer.cpp
    ${engine_dir}/src/world.cpp
    ${engine_dir}/src/world_cells.cpp
    ${engine_dir}/src/assets/asset_database.cpp
    ${engine_dir}/src/assets/asset_id.cpp
    ${engine_dir}/src/assets/asset_json.cpp
    ${engine_dir}/src/assets/asset_meta.cpp
    ${engine_dir}/src/assets/binary_file.cpp
    ${engine_dir}/src/assets/created_files.cpp
    ${engine_dir}/src/assets/dds_loader.cpp
    ${engine_dir}/src/assets/fbx_loader.cpp
    ${engine_dir}/src/assets/file_name.cpp
    ${engine_dir}/src/assets/imported_texture.cpp
    ${engine_dir}/src/assets/material_data.cpp
    ${engine_dir}/src/assets/material_file.cpp
    ${engine_dir}/src/assets/material_unpacker.cpp
    ${engine_dir}/src/assets/mesh_optimizer.cpp
    ${engine_dir}/src/assets/mesh_packer.cpp
    ${engine_dir}/src/assets/model_cache.cpp
    ${engine_dir}/src/assets/model_data.cpp
    ${engine_dir}/src/assets/picture_cache.cpp
    ${engine_dir}/src/assets/shader_cache.cpp
    ${engine_dir}/src/assets/shader_graph.cpp
    ${engine_dir}/src/assets/shader_json.cpp
    ${engine_dir}/src/assets/shader_plan.cpp
    ${engine_dir}/src/assets/shared_corners.cpp
    ${engine_dir}/src/assets/stb_image.cpp
    ${engine_dir}/src/assets/texture_cache.cpp
    ${engine_dir}/src/assets/texture_compressor.cpp
    ${engine_dir}/src/assets/texture_data.cpp
    ${engine_dir}/src/assets/texture_decoder.cpp
    ${engine_dir}/src/assets/texture_density.cpp
    ${engine_dir}/src/assets/texture_file.cpp
    ${engine_dir}/src/assets/texture_finder.cpp
    ${engine_dir}/src/assets/texture_import.cpp
    ${engine_dir}/src/assets/texture_picture.cpp
    ${engine_dir}/src/assets/texture_source.cpp
    ${engine_dir}/src/components/own_materials.cpp
    ${engine_dir}/src/components/transform.cpp
    ${engine_dir}/src/events/events.cpp
    ${engine_dir}/src/input/game_input.cpp
    ${engine_dir}/src/input/input_map.cpp
    ${engine_dir}/src/pack/pack_file.cpp
    ${engine_dir}/src/pack/pack_model.cpp
    ${engine_dir}/src/pack/pack_program.cpp
    ${engine_dir}/src/pack/pack_scene.cpp
    ${engine_dir}/src/pack/pack_texture.cpp
    ${engine_dir}/src/script/script_registry.cpp
    ${engine_dir}/src/script/script_runner.cpp
    ${engine_dir}/src/settings/setting.cpp
    ${engine_dir}/src/settings/setting_levels.cpp
    ${engine_dir}/src/settings/setting_list.cpp
    ${engine_dir}/src/settings/settings_file.cpp
    ${engine_dir}/src/settings/settings_layers.cpp
    ${engine_dir}/src/streaming/file_streamer.cpp
    ${engine_dir}/src/streaming/stream_queue.cpp
    ${editor_dir}/src/asset_pictures.cpp
    ${editor_dir}/src/build_errors.cpp
    ${editor_dir}/src/game_build.cpp
    ${editor_dir}/src/game_icon.cpp
    ${editor_dir}/src/game_source.cpp
    ${editor_dir}/src/icons.cpp
    ${editor_dir}/src/image.cpp
    ${editor_dir}/src/linear_color.cpp
    ${editor_dir}/src/material_document.cpp
    ${editor_dir}/src/material_graph.cpp
    ${editor_dir}/src/new_script.cpp
    ${editor_dir}/src/project_libraries.cpp
    ${editor_dir}/src/project_scripts.cpp
    ${editor_dir}/src/remembered_areas.cpp
    ${editor_dir}/src/scene_tree.cpp
    ${editor_dir}/src/settings_files.cpp
    ${editor_dir}/src/settings_json.cpp
    ${editor_dir}/src/surface_numbers.cpp
    ${editor_dir}/src/texture_document.cpp
    ${editor_dir}/src/world_map.cpp
    ${editor_dir}/src/world_picture.cpp
    ${editor_dir}/src/world_shapes.cpp
    ${editor_dir}/src/history/history.cpp
    ${editor_dir}/src/history/parent_change.cpp
    ${editor_dir}/src/history/transform_change.cpp
    ${editor_dir}/src/shader/make_shader.cpp
    ${editor_dir}/src/shader/material_compiler.cpp
    ${editor_dir}/src/shader/material_shader.cpp
    ${editor_dir}/src/shader/scene_shaders.cpp
    ${editor_dir}/src/shader/shader_compiler.cpp
    ${editor_dir}/src/shader/shader_writer.cpp
    ${editor_dir}/src/shader/texture_content.cpp
    ${editor_dir}/src/tools/base64.cpp
    ${editor_dir}/src/tools/json_convert.cpp
    ${editor_dir}/src/tools/log_history.cpp
    ${editor_dir}/src/tools/tool_result.cpp
    ${game_dir}/src/player_settings.cpp
    ${ui_dir}/src/action.cpp
    ${ui_dir}/src/bitmap.cpp
    ${ui_dir}/src/button.cpp
    ${ui_dir}/src/canvas.cpp
    ${ui_dir}/src/color_picker.cpp
    ${ui_dir}/src/dialog.cpp
    ${ui_dir}/src/dock_area.cpp
    ${ui_dir}/src/dock_layout.cpp
    ${ui_dir}/src/dock_panel.cpp
    ${ui_dir}/src/font.cpp
    ${ui_dir}/src/grid_view.cpp
    ${ui_dir}/src/icons.cpp
    ${ui_dir}/src/label.cpp
    ${ui_dir}/src/menu.cpp
    ${ui_dir}/src/menu_bar.cpp
    ${ui_dir}/src/node_view.cpp
    ${ui_dir}/src/number_field.cpp
    ${ui_dir}/src/number_text.cpp
    ${ui_dir}/src/panel.cpp
    ${ui_dir}/src/popup.cpp
    ${ui_dir}/src/rename_field.cpp
    ${ui_dir}/src/root.cpp
    ${ui_dir}/src/scroll_area.cpp
    ${ui_dir}/src/separator.cpp
    ${ui_dir}/src/shorten.cpp
    ${ui_dir}/src/shortcut.cpp
    ${ui_dir}/src/text_field.cpp
    ${ui_dir}/src/texture_id.cpp
    ${ui_dir}/src/texture_view.cpp
    ${ui_dir}/src/tooltip.cpp
    ${ui_dir}/src/tree_view.cpp
    ${ui_dir}/src/utf8.cpp
    ${ui_dir}/src/widget.cpp
)

target_include_directories(vellumix_tests PRIVATE ${gpu_dir} ${engine_dir}/include ${engine_dir}/src ${editor_dir}/include ${game_dir}/src ${ui_dir}/include)

target_link_libraries(vellumix_tests PRIVATE vellumix::core vellumix::math vellumix::platform vellumix::gpu vellumix::physics vellumix::project nlohmann_json::nlohmann_json ufbx stb_image meshoptimizer basisu_encoder doctest glslang glslang-default-resource-limits)

vlx_copy_engine_libraries(vellumix_tests vellumix_core vellumix_platform vellumix_gpu vellumix_physics)

set(configuration Test)
set(headers test)
configure_file(${PROJECT_SOURCE_DIR}/cmake/sdk/library_build.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/library_build.cpp @ONLY)

add_library(vellumix_test_game SHARED
    game_library/test_game.cpp
    ${engine_dir}/src/input/input_map.cpp
    ${engine_dir}/src/script/script_registry.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/library_build.cpp
)

set_target_properties(vellumix_test_game PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)

target_include_directories(vellumix_test_game PRIVATE ${engine_dir}/include)

target_link_libraries(vellumix_test_game PRIVATE vellumix::core vellumix::math vellumix::platform)

add_dependencies(vellumix_tests vellumix_shader_sources vellumix_test_game)

target_compile_definitions(vellumix_tests PRIVATE VLX_TESTS_SHADER_SOURCES="${VLX_PROGRAM_DIR}/shader_sources")

add_custom_target(vellumix_run_tests COMMAND vellumix_tests USES_TERMINAL VERBATIM)
