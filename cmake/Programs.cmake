set(VLX_BIN_DIR ${CMAKE_BINARY_DIR}/bin/$<CONFIG>)
set(VLX_SDK_SETTINGS ${CMAKE_BINARY_DIR}/sdk/$<CONFIG>.cmake)

add_custom_target(vellumix_programs ALL
    COMMAND ${CMAKE_COMMAND} -DFROM=${VLX_PROGRAM_DIR} -DTO=${VLX_BIN_DIR} -P ${CMAKE_CURRENT_LIST_DIR}/CopyPrograms.cmake
    COMMAND ${CMAKE_COMMAND} -DSETTINGS=${VLX_SDK_SETTINGS} -DSOURCE=${PROJECT_SOURCE_DIR} -DTO=${VLX_BIN_DIR}/sdk -P ${CMAKE_CURRENT_LIST_DIR}/CopySdk.cmake
    COMMENT "Copying the finished programs to bin"
    VERBATIM
)

file(GENERATE OUTPUT ${VLX_SDK_SETTINGS} CONTENT
"set(configuration $<CONFIG>)
set(definitions \"$<TARGET_PROPERTY:vellumix_engine,INTERFACE_COMPILE_DEFINITIONS>\")
set(libraries \"$<TARGET_GENEX_EVAL:vellumix_programs,$<TARGET_PROPERTY:vellumix_programs,VLX_LIBRARY_FILES>>\")
")

function(vlx_add_program name)
    add_executable(${name}_program ${ARGN})
    set_target_properties(${name}_program PROPERTIES OUTPUT_NAME ${name} RUNTIME_OUTPUT_DIRECTORY ${VLX_PROGRAM_DIR})
    add_dependencies(vellumix_programs ${name}_program)

    add_custom_target(${name})
    add_dependencies(${name} vellumix_programs)
endfunction()

function(vlx_add_engine_library name)
    add_library(${name} SHARED ${ARGN})
    set_target_properties(${name} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON RUNTIME_OUTPUT_DIRECTORY ${VLX_PROGRAM_DIR})
    set_property(GLOBAL APPEND PROPERTY VLX_ENGINE_LIBRARIES ${name})
    set_property(TARGET vellumix_programs APPEND PROPERTY VLX_LIBRARY_FILES $<TARGET_LINKER_FILE:${name}>)
endfunction()

function(vlx_copy_engine_libraries target)
    foreach(library IN LISTS ARGN)
        list(APPEND files $<TARGET_FILE:${library}>)
    endforeach()

    add_custom_target(${target}_libraries
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:${target}>
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${files} $<TARGET_FILE_DIR:${target}>
        COMMENT "Copying the engine libraries for ${target}"
        VERBATIM
    )

    add_dependencies(${target} ${target}_libraries)
endfunction()
