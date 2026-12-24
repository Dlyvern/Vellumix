add_library(vellumix_remote STATIC
    src/line_socket.cpp
)
add_library(vellumix::remote ALIAS vellumix_remote)

target_include_directories(vellumix_remote PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(vellumix_remote PUBLIC vellumix::net)
