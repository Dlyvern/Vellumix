add_library(vellumix_platform STATIC
    window.cpp
    input.cpp
    frame_limiter.cpp
)
add_library(vellumix::platform ALIAS vellumix_platform)

if(WIN32)
    target_sources(vellumix_platform PRIVATE process_win32.cpp precise_sleep_win32.cpp)
    target_link_libraries(vellumix_platform PRIVATE psapi)
else()
    target_sources(vellumix_platform PRIVATE process_linux.cpp precise_sleep_linux.cpp)
endif()

target_include_directories(vellumix_platform
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(vellumix_platform
    PUBLIC  vellumix::core vellumix::math
    PRIVATE glfw
)
