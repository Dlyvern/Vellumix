add_executable(vellumix_editor
    src/main.cpp
    src/stb_image.cpp
    src/editor_camera.cpp
    src/editor.cpp
    src/editor_style.cpp
    src/frame_timer.cpp
    src/stats_panel.cpp
    src/imgui_input.cpp
    src/imgui_pass.cpp
    src/spirv.cpp
)

target_include_directories(vellumix_editor PRIVATE include)

target_link_libraries(vellumix_editor PRIVATE vellumix::platform vellumix::gpu vellumix::graph vellumix::math vellumix::engine stb_image imgui)

vlx_compile_shaders(vellumix_editor
    shaders/static_mesh.vert
    shaders/static_mesh.frag
    shaders/imgui.vert
    shaders/imgui.frag
)
