add_library(vellumix_project STATIC
    src/project.cpp
    src/project_loader.cpp
)

add_library(vellumix::project ALIAS vellumix_project)

target_include_directories(vellumix_project PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(vellumix_project PUBLIC vellumix::core PRIVATE nlohmann_json::nlohmann_json)