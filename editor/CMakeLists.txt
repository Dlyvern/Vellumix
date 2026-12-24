add_executable(vellumix_editor
    src/main.cpp
    src/test_scene.cpp
    src/editor_camera.cpp
    src/editor.cpp
    src/editor_style.cpp
    src/frame_timer.cpp
    src/stats_panel.cpp
    src/hierarchy_panel.cpp
    src/inspector_panel.cpp
    src/imgui_input.cpp
    src/imgui_pass.cpp
    src/selection_outline.cpp
    src/entity_picker.cpp
    src/history/history.cpp
    src/history/transform_change.cpp
    src/image.cpp
    src/viewport_capture.cpp
    src/tools/base64.cpp
    src/tools/camera_tools.cpp
    src/tools/capture_tools.cpp
    src/tools/json_convert.cpp
    src/tools/remote_control.cpp
    src/tools/remote_server.cpp
    src/tools/scene_tools.cpp
    src/tools/settings_tools.cpp
    src/tools/status_tools.cpp
    src/tools/tool_registry.cpp
    src/tools/tool_result.cpp
    src/play_session.cpp
)

target_include_directories(vellumix_editor PRIVATE include)

target_link_libraries(vellumix_editor PRIVATE vellumix::platform vellumix::gpu vellumix::graph vellumix::math vellumix::engine vellumix::remote imgui imguizmo stb_image nlohmann_json::nlohmann_json)

vlx_compile_shaders(vellumix_editor
    shaders/imgui.vert
    shaders/imgui.frag
    shaders/selection_mask.vert
    shaders/selection_mask.frag
    ../engine/shaders/fullscreen.vert
    shaders/selection_outline.frag
    shaders/entity_id.frag
)
