if(NOT VLX_UI_DEFAULT_RENDERER)
    message(FATAL_ERROR "Folio needs the default ui renderer. Configure with -DVLX_UI_DEFAULT_RENDERER=ON.")
endif()

add_executable(vellumix_folio
    src/main.cpp
    src/editor_launcher.cpp
    src/icons.cpp
    src/json_file.cpp
    src/new_project.cpp
    src/new_project_dialog.cpp
    src/notice_bar.cpp
    src/project_details.cpp
    src/project_item.cpp
    src/project_list.cpp
    src/projects_page.cpp
    src/settings.cpp
    src/settings_dialog.cpp
)

target_link_libraries(vellumix_folio PRIVATE vellumix::platform vellumix::gpu vellumix::graph vellumix::project vellumix::ui nlohmann_json::nlohmann_json)

add_dependencies(vellumix_folio vellumix_editor)

target_compile_definitions(vellumix_folio PRIVATE
    VLX_FOLIO_FONT_DIR="${PROJECT_SOURCE_DIR}/ui/fonts"
    VLX_FOLIO_EDITOR="$<TARGET_FILE:vellumix_editor>"
    VLX_FOLIO_WORKING_DIR="${PROJECT_SOURCE_DIR}"
    VLX_FOLIO_EDITOR_LOG="${CMAKE_CURRENT_BINARY_DIR}/editor.log"
    VLX_FOLIO_ENGINE_VERSION="${PROJECT_VERSION}"
)
