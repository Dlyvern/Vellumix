if(NOT VLX_UI_DEFAULT_RENDERER)
    message(FATAL_ERROR "Folio needs the default ui renderer. Configure with -DVLX_UI_DEFAULT_RENDERER=ON.")
endif()

vlx_add_program(vellumix_folio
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

target_link_libraries(vellumix_folio_program PRIVATE vellumix::platform vellumix::gpu vellumix::graph vellumix::project vellumix::ui nlohmann_json::nlohmann_json)

target_compile_definitions(vellumix_folio_program PRIVATE
    VLX_FOLIO_EDITOR_FILE="$<TARGET_FILE_NAME:vellumix_editor_program>"
    VLX_FOLIO_ENGINE_VERSION="${PROJECT_VERSION}"
)
