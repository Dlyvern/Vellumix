add_library(vellumix_net STATIC
    src/ip_address.cpp
    src/tcp_listener.cpp
    src/tcp_socket.cpp
)
add_library(vellumix::net ALIAS vellumix_net)

if(WIN32)
    target_sources(vellumix_net PRIVATE src/socket_win32.cpp)
    target_link_libraries(vellumix_net PRIVATE ws2_32)
else()
    target_sources(vellumix_net PRIVATE src/socket_posix.cpp)
endif()

target_include_directories(vellumix_net
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(vellumix_net PUBLIC vellumix::core)
