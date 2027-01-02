vlx_add_program(vellumix_editor
    src/main.cpp
    src/asset_folders.cpp
    src/asset_pictures.cpp
    src/build_errors.cpp
    src/build_game_dialog.cpp
    src/build_source.cpp
    src/collider_fit.cpp
    src/content_browser_view.cpp
    src/decal_placement.cpp
    src/decal_placer.cpp
    src/default_scene.cpp
    src/editor_camera.cpp
    src/editor.cpp
    src/editor_ui.cpp
    src/file_menu.cpp
    src/file_picker.cpp
    src/format_bytes.cpp
    src/frame_timer.cpp
    src/game_build.cpp
    src/game_icon.cpp
    src/game_source.cpp
    src/gizmo.cpp
    src/hierarchy_view.cpp
    src/icon_field.cpp
    src/icons.cpp
    src/import_dialog.cpp
    src/inspector_view.cpp
    src/layout_file.cpp
    src/light_probe_fill.cpp
    src/linear_color.cpp
    src/list_picker.cpp
    src/loading_card.cpp
    src/loading_notice.cpp
    src/material_document.cpp
    src/material_graph.cpp
    src/material_nodes.cpp
    src/material_picker.cpp
    src/material_picture_drawer.cpp
    src/material_slots.cpp
    src/material_tabs.cpp
    src/material_values.cpp
    src/material_view.cpp
    src/mesh_picker.cpp
    src/model_box.cpp
    src/new_material_dialog.cpp
    src/new_script.cpp
    src/new_script_dialog.cpp
    src/path_bar.cpp
    src/preview_view.cpp
    src/project_libraries.cpp
    src/project_scripts.cpp
    src/property_list.cpp
    src/remembered_areas.cpp
    src/scene_dialogs.cpp
    src/scene_selection.cpp
    src/scene_tree.cpp
    src/script_errors_tab.cpp
    src/script_status.cpp
    src/setting_row.cpp
    src/settings_dialog.cpp
    src/settings_files.cpp
    src/settings_json.cpp
    src/stats_data.cpp
    src/stats_view.cpp
    src/surface_depths.cpp
    src/surface_numbers.cpp
    src/surface_picker.cpp
    src/texture_document.cpp
    src/texture_field.cpp
    src/texture_picker.cpp
    src/texture_pictures.cpp
    src/texture_tab.cpp
    src/texture_window.cpp
    src/viewport_camera.cpp
    src/viewport_view.cpp
    src/volume_outline.cpp
    src/vs_code.cpp
    src/world_map.cpp
    src/world_map_view.cpp
    src/world_picture.cpp
    src/world_shapes.cpp
    src/entity_drawer.cpp
    src/selection_outline.cpp
    src/entity_picker.cpp
    src/history/history.cpp
    src/history/parent_change.cpp
    src/history/transform_change.cpp
    src/image.cpp
    src/shader/child_values.cpp
    src/shader/make_shader.cpp
    src/shader/material_compiler.cpp
    src/shader/material_shader.cpp
    src/shader/scene_shaders.cpp
    src/shader/shader_compiler.cpp
    src/shader/shader_nodes.cpp
    src/shader/shader_values.cpp
    src/shader/shader_writer.cpp
    src/shader/texture_content.cpp
    src/viewport_capture.cpp
    src/window_capture.cpp
    src/tools/base64.cpp
    src/tools/camera_tools.cpp
    src/tools/camera_view.cpp
    src/tools/capture_tools.cpp
    src/tools/frame_tools.cpp
    src/tools/frame_wait.cpp
    src/tools/json_convert.cpp
    src/tools/log_history.cpp
    src/tools/log_tools.cpp
    src/tools/performance_run.cpp
    src/tools/remote_control.cpp
    src/tools/remote_server.cpp
    src/tools/scene_tools.cpp
    src/tools/settings_tools.cpp
    src/tools/status_tools.cpp
    src/tools/test_mode.cpp
    src/tools/tool_registry.cpp
    src/tools/tool_result.cpp
    src/tools/view_capture_run.cpp
    src/tools/window_capture_run.cpp
    src/tools/window_tools.cpp
    src/tools/world_tools.cpp
    src/play_session.cpp
    src/scene_document.cpp
)

target_include_directories(vellumix_editor_program PRIVATE include)

target_link_libraries(vellumix_editor_program PRIVATE vellumix::platform vellumix::gpu vellumix::graph vellumix::math vellumix::engine vellumix::remote vellumix::project vellumix::ui stb_image nlohmann_json::nlohmann_json glslang glslang-default-resource-limits)

add_dependencies(vellumix_editor_program vellumix_shader_sources)

get_property(engine_libraries GLOBAL PROPERTY VLX_ENGINE_LIBRARIES)
list(TRANSFORM engine_libraries REPLACE "(.+)" "\"$<TARGET_FILE_NAME:\\1>\"")
list(JOIN engine_libraries "," engine_libraries)

target_compile_definitions(vellumix_editor_program PRIVATE
    VLX_EDITOR_VERSION="${PROJECT_VERSION}"
    VLX_EDITOR_GAME_FILE="$<TARGET_FILE_NAME:vellumix_game_program>"
    VLX_EDITOR_GAME_LIBRARIES=${engine_libraries}
)

if(MSVC)
    target_link_options(vellumix_editor_program PRIVATE $<$<CONFIG:Release>:/SUBSYSTEM:WINDOWS> $<$<CONFIG:Release>:/ENTRY:mainCRTStartup>)
endif()

vlx_copy_dlss(vellumix_editor_program)

vlx_compile_shaders(vellumix_editor_program
    shaders/selection_mask.vert
    shaders/selection_mask.frag
    shaders/selection_outline.frag
    shaders/entity_id.frag
    shaders/surface_depths.frag
    INCLUDES ${PROJECT_SOURCE_DIR}/engine/shaders
)
