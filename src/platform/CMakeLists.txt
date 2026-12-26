add_library(vellumix_platform STATIC
    window.cpp
    clipboard.cpp
    input.cpp
    frame_limiter.cpp
)
add_library(vellumix::platform ALIAS vellumix_platform)

if(WIN32)
    target_sources(vellumix_platform PRIVATE child_process_win32.cpp process_win32.cpp precise_sleep_win32.cpp splash_window_win32.cpp user_directory_win32.cpp window_frame_win32.cpp)
    target_link_libraries(vellumix_platform PRIVATE psapi shell32 ole32 uuid comctl32 dwmapi)
else()
    target_sources(vellumix_platform PRIVATE child_process_posix.cpp process_linux.cpp precise_sleep_linux.cpp splash_window_linux.cpp user_directory_linux.cpp window_frame_linux.cpp)
endif()

target_include_directories(vellumix_platform
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(vellumix_platform
    PUBLIC  vellumix::core vellumix::math
    PRIVATE glfw
)
