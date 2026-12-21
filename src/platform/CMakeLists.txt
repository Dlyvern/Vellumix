add_library(vellumix_platform STATIC
    window.cpp
)
add_library(vellumix::platform ALIAS vellumix_platform)

target_include_directories(vellumix_platform
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(vellumix_platform
    PUBLIC  vellumix::core
    PRIVATE glfw
)
