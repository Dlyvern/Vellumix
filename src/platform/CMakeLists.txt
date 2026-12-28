add_library(vellumix_platform STATIC
    window.cpp
    clipboard.cpp
    input.cpp
    frame_limiter.cpp
    crash_report.cpp
    diagnostics.cpp
    file_dialog.cpp
    local_clock.cpp
    log_file.cpp
    private_paths.cpp
    text_buffer.cpp
)
add_library(vellumix::platform ALIAS vellumix_platform)

if(WIN32)
    target_sources(vellumix_platform PRIVATE child_process_win32.cpp crash_handler_win32.cpp file_dialog_win32.cpp process_win32.cpp precise_sleep_win32.cpp raw_file_win32.cpp splash_window_win32.cpp system_info_win32.cpp user_directory_win32.cpp window_frame_win32.cpp)
    target_link_libraries(vellumix_platform PRIVATE psapi shell32 ole32 uuid comctl32 dwmapi advapi32 dbghelp)
else()
    target_sources(vellumix_platform PRIVATE child_process_posix.cpp crash_handler_linux.cpp file_dialog_linux.cpp process_linux.cpp precise_sleep_linux.cpp raw_file_linux.cpp splash_window_linux.cpp system_info_linux.cpp user_directory_linux.cpp window_frame_linux.cpp)
    target_link_libraries(vellumix_platform PRIVATE ${CMAKE_DL_LIBS})
endif()

target_compile_definitions(vellumix_platform PRIVATE VLX_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

target_include_directories(vellumix_platform
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(vellumix_platform
    PUBLIC  vellumix::core vellumix::math
    PRIVATE glfw
)
