# The folder "game_files" beside the editor holds what every finished game needs beside its program:
# the licenses of the software inside the game and, on Windows, the C++ library of Microsoft.
# Build Game... copies everything that lies in it into the game.

set(VLX_GAME_FILES_DIR ${CMAKE_BINARY_DIR}/game_files)

function(vlx_add_license name)
    string(REPEAT "=" 80 line)
    string(APPEND licenses "\n${line}\n${name}\n${line}\n")

    foreach(file IN LISTS ARGN)
        file(READ ${PROJECT_SOURCE_DIR}/vendor/${file} license)
        string(APPEND licenses "\n${license}\n")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/vendor/${file})
    endforeach()

    set(licenses "${licenses}" PARENT_SCOPE)
endfunction()

# A library that becomes part of the game needs a line here
function(vlx_write_licenses)
    set(licenses "This game contains the software below. Each name is followed by its license.\n")

    vlx_add_license("Basis Universal" basis_universal/NOTICE basis_universal/LICENSE basis_universal/LICENSES/BSD-3-clause.txt basis_universal/LICENSES/MIT.txt)
    vlx_add_license("FidelityFX Super Resolution" fidelityfx/LICENSE.txt)
    vlx_add_license("GLFW" glfw/LICENSE.md)
    vlx_add_license("GLM" glm/copying.txt)
    vlx_add_license("Jolt Physics" jolt/LICENSE)
    vlx_add_license("JSON for Modern C++" json/LICENSE.MIT)
    vlx_add_license("meshoptimizer" meshoptimizer/LICENSE.md)

    if(VLX_DLSS)
        vlx_add_license("NVIDIA DLSS" dlss/LICENSE.txt)
    endif()

    vlx_add_license("Roboto, Copyright 2011 Google Inc., Apache License 2.0" basis_universal/LICENSES/Apache-2.0.txt)
    vlx_add_license("stb_image" stb/LICENSE)
    vlx_add_license("ufbx" ufbx/LICENSE)
    vlx_add_license("volk" volk/LICENSE.md)
    vlx_add_license("Vulkan-Headers" Vulkan-Headers/LICENSES/MIT.txt)
    vlx_add_license("Vulkan Memory Allocator" VulkanMemoryAllocator/LICENSE.txt)

    file(CONFIGURE OUTPUT ${VLX_GAME_FILES_DIR}/licenses/licenses.txt CONTENT "@licenses@" @ONLY)
endfunction()

# All files of the library, because the scripts of a game may need more of them than the engine
# Searched again on every run, so that the files are never older than the compiler
function(vlx_copy_cpp_library)
    unset(MSVC_REDIST_DIR CACHE)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_NO_WARNINGS TRUE)
    include(InstallRequiredSystemLibraries)

    set(files ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS})

    if(files)
        file(COPY ${files} DESTINATION ${VLX_GAME_FILES_DIR}/cpp_library)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${files})
    else()
        message(WARNING "The C++ library was not found in Visual Studio. Finished games will not start on computers without it")
    endif()
endfunction()

function(vlx_add_game_files target)
    set(folder ${VLX_PROGRAM_DIR}/game_files)

    vlx_write_licenses()
    set(sources ${VLX_GAME_FILES_DIR}/licenses)

    # A Debug game needs the Debug version of the library, which Microsoft does not allow to give away
    if(MSVC)
        vlx_copy_cpp_library()
        list(APPEND sources "$<$<NOT:$<CONFIG:Debug>>:${VLX_GAME_FILES_DIR}/cpp_library>")
    endif()

    file(GLOB files ${VLX_GAME_FILES_DIR}/*/*)

    add_custom_command(
        OUTPUT  ${folder}/licenses.txt
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${sources} ${folder}
        DEPENDS ${files}
        COMMENT "Copying the files for finished games"
        COMMAND_EXPAND_LISTS
        VERBATIM
    )

    target_sources(${target} PRIVATE ${folder}/licenses.txt)
endfunction()
