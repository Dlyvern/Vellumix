add_executable(vellumix_mcp
    src/main.cpp
    src/bridge_tools.cpp
    src/editor_link.cpp
    src/mcp_server.cpp
    src/stdin_reader.cpp
)

if(WIN32)
    target_sources(vellumix_mcp PRIVATE src/child_process_win32.cpp)
else()
    target_sources(vellumix_mcp PRIVATE src/child_process_posix.cpp)
endif()

target_include_directories(vellumix_mcp PRIVATE include)

find_package(Threads REQUIRED)

target_link_libraries(vellumix_mcp PRIVATE vellumix::remote nlohmann_json::nlohmann_json Threads::Threads)

get_property(VLX_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)

target_compile_definitions(vellumix_mcp PRIVATE
    VLX_BRIDGE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    VLX_BRIDGE_BUILD_DIR="${CMAKE_BINARY_DIR}"
    VLX_BRIDGE_CMAKE="${CMAKE_COMMAND}"
    VLX_BRIDGE_EDITOR_FILE="$<TARGET_FILE_NAME:vellumix_editor>"
    VLX_BRIDGE_MULTI_CONFIG=$<BOOL:${VLX_MULTI_CONFIG}>
)
