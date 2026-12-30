add_library(vellumix_ui STATIC
    src/widget.cpp
    src/action.cpp
    src/bitmap.cpp
    src/button.cpp
    src/canvas.cpp
    src/checkbox.cpp
    src/color_picker.cpp
    src/combo_box.cpp
    src/dialog.cpp
    src/dock_area.cpp
    src/dock_layout.cpp
    src/dock_panel.cpp
    src/font.cpp
    src/grid_view.cpp
    src/icons.cpp
    src/image.cpp
    src/label.cpp
    src/menu.cpp
    src/menu_bar.cpp
    src/node_view.cpp
    src/number_field.cpp
    src/number_text.cpp
    src/panel.cpp
    src/pixel_renderer.cpp
    src/popup.cpp
    src/progress_bar.cpp
    src/rename_field.cpp
    src/root.cpp
    src/scroll_area.cpp
    src/section.cpp
    src/separator.cpp
    src/shortcut.cpp
    src/shorten.cpp
    src/slider.cpp
    src/splitter.cpp
    src/tab_bar.cpp
    src/text_field.cpp
    src/texture_id.cpp
    src/texture_view.cpp
    src/title_bar.cpp
    src/tooltip.cpp
    src/tree_view.cpp
    src/utf8.cpp
)

option(VLX_UI_DEFAULT_RENDERER "Build the default ui renderer" ON)

add_library(vellumix::ui ALIAS vellumix_ui)

target_include_directories(vellumix_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(vellumix_ui PUBLIC vellumix::platform PRIVATE stb_image)

set(font ${CMAKE_CURRENT_SOURCE_DIR}/fonts/Roboto-Medium.ttf)
set(font_copy ${VLX_PROGRAM_DIR}/fonts/Roboto-Medium.ttf)

add_custom_command(
    OUTPUT  ${font_copy}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${VLX_PROGRAM_DIR}/fonts
    COMMAND ${CMAKE_COMMAND} -E copy ${font} ${font_copy}
    DEPENDS ${font}
    COMMENT "Copying the font"
    VERBATIM
)

target_sources(vellumix_ui PRIVATE ${font_copy})

if(VLX_UI_DEFAULT_RENDERER)
    target_sources(vellumix_ui PRIVATE src/ui_renderer.cpp)
    target_link_libraries(vellumix_ui PUBLIC vellumix::gpu)

    vlx_compile_shaders(vellumix_ui
        shaders/ui.vert
        shaders/ui.frag
    )
endif()
