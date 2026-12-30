add_executable(vellumix_mcp
    src/main.cpp
    src/bridge_tools.cpp
    src/editor_link.cpp
    src/mcp_server.cpp
    src/stdin_reader.cpp
)

target_include_directories(vellumix_mcp PRIVATE include)

find_package(Threads REQUIRED)

target_link_libraries(vellumix_mcp PRIVATE vellumix::platform vellumix::remote nlohmann_json::nlohmann_json Threads::Threads)

target_compile_definitions(vellumix_mcp PRIVATE VLX_BRIDGE_EDITOR_FILE="$<TARGET_FILE_NAME:vellumix_editor_program>")

vlx_copy_engine_libraries(vellumix_mcp vellumix_core vellumix_platform)
