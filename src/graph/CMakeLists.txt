vlx_add_engine_library(vellumix_graph
    render_graph.cpp
)
add_library(vellumix::graph ALIAS vellumix_graph)

target_include_directories(vellumix_graph
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(vellumix_graph
    PUBLIC vellumix::gpu
)
