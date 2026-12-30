cmake_minimum_required(VERSION 3.25)
project(Vellumix VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Editor, Folio and the game program with everything they load beside them, one folder per configuration
set(VLX_PROGRAM_DIR ${CMAKE_BINARY_DIR}/parts/$<CONFIG>)

include(cmake/Programs.cmake)
include(cmake/CompileShaders.cmake)
include(cmake/Dlss.cmake)
include(cmake/GameFiles.cmake)

if(MSVC)
    set(CMAKE_VS_GLOBALS UseMultiToolTask=true EnforceProcessCountAcrossBuilds=true)

    add_compile_options(/MP $<$<CONFIG:Release>:/Z7>)
    add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF> $<$<CONFIG:Release>:/PDBALTPATH:$<TARGET_PDB_FILE_NAME:$<TARGET_PROPERTY:NAME>>>)
endif()

add_subdirectory(vendor SYSTEM)

add_subdirectory(src)

add_subdirectory(net)

add_subdirectory(physics)

add_subdirectory(remote)

add_subdirectory(engine)

add_subdirectory(game)

add_subdirectory(editor)

add_subdirectory(bridge)

add_subdirectory(project)

add_subdirectory(ui)

add_subdirectory(hub)

add_subdirectory(tests)
