find_program(GLSLC glslc HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")

if(NOT GLSLC)
    message(FATAL_ERROR "glslc not found. Install the Vulkan SDK, or pass -DGLSLC=<path to glslc>.")
endif()

option(VLX_SHADER_DEBUG_INFO "Keep the GLSL source inside Release shaders, so NVIDIA Nsight can point to source lines" OFF)

set(VLX_SHADER_INCLUDE_DIR ${CMAKE_CURRENT_LIST_DIR}/../shaders)
cmake_path(ABSOLUTE_PATH VLX_SHADER_INCLUDE_DIR NORMALIZE)

# vlx_copy_shader_sources(<new target> <file> ...)
# Copies GLSL files to shader_sources beside the programs. The editor compiles custom materials from them.
function(vlx_copy_shader_sources target)
    set(output_dir ${VLX_PROGRAM_DIR}/shader_sources)

    foreach(source IN LISTS ARGN)
        get_filename_component(name ${source} NAME)
        list(APPEND outputs ${output_dir}/${name})
    endforeach()

    add_custom_command(
        OUTPUT  ${outputs}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${output_dir}
        COMMAND ${CMAKE_COMMAND} -E copy ${ARGN} ${output_dir}
        COMMAND ${CMAKE_COMMAND} -E touch ${outputs}
        DEPENDS ${ARGN}
        COMMENT "Copying shader sources"
        VERBATIM
    )

    add_custom_target(${target} DEPENDS ${outputs})
endfunction()

# vlx_compile_shaders(<target> shaders/a.vert shaders/a.frag ...)
# Compiles GLSL to shaders/<name>.spv beside the programs, gpu::loadShader("<name>") loads it.
# All modules share that folder, so a name can exist only once.
# INCLUDES <dir> ... at the end adds folders in which #include looks for files.
function(vlx_compile_shaders target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "INCLUDES")

    set(output_dir ${VLX_PROGRAM_DIR}/shaders)
    set(depfile_dir ${CMAKE_CURRENT_BINARY_DIR}/shader_includes/$<CONFIG>)

    set(include_options -I ${VLX_SHADER_INCLUDE_DIR})

    foreach(include_dir IN LISTS arg_INCLUDES)
        list(APPEND include_options -I ${include_dir})
    endforeach()

    foreach(shader IN LISTS arg_UNPARSED_ARGUMENTS)
        get_filename_component(name ${shader} NAME)
        set(source ${CMAKE_CURRENT_SOURCE_DIR}/${shader})
        set(output ${output_dir}/${name}.spv)
        set(depfile ${depfile_dir}/${name}.d)

        get_property(known_shaders GLOBAL PROPERTY VLX_SHADER_NAMES)

        if(name IN_LIST known_shaders)
            message(FATAL_ERROR "There are two shaders with the name ${name}, one of them needs another name")
        endif()

        set_property(GLOBAL APPEND PROPERTY VLX_SHADER_NAMES ${name})

        add_custom_command(
            OUTPUT  ${output}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${output_dir} ${depfile_dir}
            COMMAND ${GLSLC} --target-env=vulkan1.3 $<$<OR:$<CONFIG:Debug>,$<BOOL:${VLX_SHADER_DEBUG_INFO}>>:-g> ${include_options} -MD -MF ${depfile} -o ${output} ${source}
            DEPENDS ${source}
            DEPFILE ${depfile}
            COMMENT "Compiling shader ${name}"
            COMMAND_EXPAND_LISTS
            VERBATIM
        )

        list(APPEND outputs ${output})
    endforeach()

    target_sources(${target} PRIVATE ${outputs})
endfunction()
