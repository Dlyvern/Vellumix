find_program(GLSLC glslc HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")

if(NOT GLSLC)
    message(FATAL_ERROR "glslc not found. Install the Vulkan SDK, or pass -DGLSLC=<path to glslc>.")
endif()

set(VLX_SHADER_INCLUDE_DIR ${CMAKE_CURRENT_LIST_DIR}/../shaders)
cmake_path(ABSOLUTE_PATH VLX_SHADER_INCLUDE_DIR NORMALIZE)

# vlx_compile_shaders(<target> shaders/a.vert shaders/a.frag ...)
# Compiles GLSL to <build dir>/shaders/<name>.spv and defines VLX_SHADER_DIR for <target>.
function(vlx_compile_shaders target)
    set(output_dir ${CMAKE_CURRENT_BINARY_DIR}/shaders)
    file(MAKE_DIRECTORY ${output_dir})

    foreach(shader IN LISTS ARGN)
        get_filename_component(name ${shader} NAME)
        set(source ${CMAKE_CURRENT_SOURCE_DIR}/${shader})
        set(output ${output_dir}/${name}.spv)

        add_custom_command(
            OUTPUT  ${output}
            COMMAND ${GLSLC} --target-env=vulkan1.3 $<$<CONFIG:Debug>:-g> -I ${VLX_SHADER_INCLUDE_DIR} -MD -MF ${output}.d -o ${output} ${source}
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
