cmake_minimum_required(VERSION 3.25)
project(Vellumix VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/CompileShaders.cmake)
include(cmake/Dlss.cmake)

if(MSVC)
    add_compile_options($<$<CONFIG:Release>:/Z7>)
    add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF> $<$<CONFIG:Release>:/PDBALTPATH:$<TARGET_PROPERTY:NAME>.pdb>)
endif()

add_subdirectory(vendor SYSTEM)

add_subdirectory(src)

add_subdirectory(net)

add_subdirectory(physics)

add_subdirectory(remote)

add_subdirectory(engine)

add_subdirectory(editor)

add_subdirectory(bridge)

add_subdirectory(project)

add_subdirectory(ui)

add_subdirectory(hub)

add_subdirectory(tests)
