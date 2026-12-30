find_package(Threads REQUIRED)

vlx_add_engine_library(vellumix_core
    log.cpp
    profiler.cpp
    thread_pool.cpp
    work_queue.cpp
)
add_library(vellumix::core ALIAS vellumix_core)

target_link_libraries(vellumix_core PUBLIC Threads::Threads)

target_include_directories(vellumix_core
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(vellumix_core PUBLIC $<$<CONFIG:Debug>:VLX_DEBUG>)