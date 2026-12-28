find_program(GLSLC glslc HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")

if(NOT GLSLC)
    message(FATAL_ERROR "glslc not found. Install the Vulkan SDK, or pass -DGLSLC=<path to glslc>.")
endif()

option(VLX_SHADER_DEBUG_INFO "Keep the GLSL source inside Release shaders, so NVIDIA Nsight can point to source lines" OFF)

set(VLX_SHADER_INCLUDE_DIR ${CMAKE_CURRENT_LIST_DIR}/../shaders)
cmake_path(ABSOLUTE_PATH VLX_SHADER_INCLUDE_DIR NORMALIZE)

# vlx_compile_shaders(<target> shaders/a.vert shaders/a.frag ...)
# Compiles GLSL to <build dir>/shaders/<name>.spv and defines VLX_SHADER_DIR for <target>.
# INCLUDES <dir> ... at the end adds folders in which #include looks for files.
function(vlx_compile_shaders target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "INCLUDES")

    set(output_dir ${CMAKE_CURRENT_BINARY_DIR}/shaders)
    file(MAKE_DIRECTORY ${output_dir})

    set(include_options -I ${VLX_SHADER_INCLUDE_DIR})

    foreach(include_dir IN LISTS arg_INCLUDES)
        list(APPEND include_options -I ${include_dir})
    endforeach()

    foreach(shader IN LISTS arg_UNPARSED_ARGUMENTS)
        get_filename_component(name ${shader} NAME)
        set(source ${CMAKE_CURRENT_SOURCE_DIR}/${shader})
        set(output ${output_dir}/${name}.spv)

        add_custom_command(
            OUTPUT  ${output}
            COMMAND ${GLSLC} --target-env=vulkan1.3 $<$<OR:$<CONFIG:Debug>,$<BOOL:${VLX_SHADER_DEBUG_INFO}>>:-g> ${include_options} -MD -MF ${output}.d -o ${output} ${source}
            DEPENDS ${source}
            DEPFILE ${output}.d
            COMMENT "Compiling shader ${name}"
            COMMAND_EXPAND_LISTS
            VERBATIM
        )

        list(APPEND outputs ${output})
    endforeach()

    target_sources(${target} PRIVATE ${outputs})
    target_compile_definitions(${target} PRIVATE VLX_SHADER_DIR="${output_dir}")
endfunction()
