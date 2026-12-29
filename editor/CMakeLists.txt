add_executable(vellumix_editor
    src/main.cpp
    src/asset_folders.cpp
    src/collider_fit.cpp
    src/content_browser_view.cpp
    src/default_scene.cpp
    src/editor_camera.cpp
    src/editor.cpp
    src/editor_ui.cpp
    src/file_menu.cpp
    src/file_picker.cpp
    src/format_bytes.cpp
    src/frame_timer.cpp
    src/gizmo.cpp
    src/hierarchy_view.cpp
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
    src/material_slots.cpp
    src/material_tabs.cpp
    src/material_values.cpp
    src/material_view.cpp
    src/mesh_picker.cpp
    src/model_box.cpp
    src/new_material_dialog.cpp
    src/path_bar.cpp
    src/preview_view.cpp
    src/property_list.cpp
    src/scene_dialogs.cpp
    src/scene_selection.cpp
    src/scene_tree.cpp
    src/setting_row.cpp
    src/settings_dialog.cpp
    src/settings_files.cpp
    src/settings_json.cpp
    src/stats_data.cpp
    src/stats_view.cpp
    src/texture_document.cpp
    src/texture_picker.cpp
    src/texture_pictures.cpp
    src/texture_tab.cpp
    src/texture_window.cpp
    src/viewport_camera.cpp
    src/viewport_view.cpp
    src/entity_drawer.cpp
    src/selection_outline.cpp
    src/entity_picker.cpp
    src/history/history.cpp
    src/history/parent_change.cpp
    src/history/transform_change.cpp
    src/image.cpp
    src/viewport_capture.cpp
    src/tools/base64.cpp
    src/tools/camera_tools.cpp
    src/tools/camera_view.cpp
    src/tools/capture_tools.cpp
    src/tools/folder_comparison.cpp
    src/tools/frame_tools.cpp
    src/tools/frame_wait.cpp
    src/tools/json_convert.cpp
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
    src/play_session.cpp
    src/scene_document.cpp
)

target_include_directories(vellumix_editor PRIVATE include)

target_link_libraries(vellumix_editor PRIVATE vellumix::platform vellumix::gpu vellumix::graph vellumix::math vellumix::engine vellumix::remote vellumix::project vellumix::ui stb_image nlohmann_json::nlohmann_json)

target_compile_definitions(vellumix_editor PRIVATE
    VLX_EDITOR_FONT_DIR="${PROJECT_SOURCE_DIR}/ui/fonts"
    VLX_EDITOR_VERSION="${PROJECT_VERSION}"
)

if(MSVC)
    target_link_options(vellumix_editor PRIVATE $<$<CONFIG:Release>:/SUBSYSTEM:WINDOWS> $<$<CONFIG:Release>:/ENTRY:mainCRTStartup>)
endif()

vlx_copy_dlss(vellumix_editor)

vlx_compile_shaders(vellumix_editor
    shaders/selection_mask.vert
    shaders/selection_mask.frag
    ../engine/shaders/fullscreen.vert
    shaders/selection_outline.frag
    shaders/entity_id.frag
    INCLUDES ${PROJECT_SOURCE_DIR}/engine/shaders
)
