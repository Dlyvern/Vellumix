find_package(Threads REQUIRED)

add_library(vellumix_core STATIC
    log.cpp
    profiler.cpp
    thread_pool.cpp
)
add_library(vellumix::core ALIAS vellumix_core)

target_link_libraries(vellumix_core PUBLIC Threads::Threads)

target_include_directories(vellumix_core
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(vellumix_core PUBLIC $<$<CONFIG:Debug>:VLX_DEBUG>)