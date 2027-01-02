include(${SETTINGS})

function(copy_to_sdk file name)
    cmake_path(GET name PARENT_PATH folder)
    file(MAKE_DIRECTORY ${TO}/${folder})
    file(COPY_FILE ${file} ${TO}/${name} ONLY_IF_DIFFERENT)
    set_property(GLOBAL APPEND PROPERTY SDK_FILES ${name})
endfunction()

set(contents "${definitions}")

foreach(folder include engine/include physics/include)
    file(GLOB_RECURSE names RELATIVE ${SOURCE}/${folder} ${SOURCE}/${folder}/*.hpp)

    foreach(name IN LISTS names)
        copy_to_sdk(${SOURCE}/${folder}/${name} include/${name})
        file(SHA256 ${SOURCE}/${folder}/${name} hash)
        string(APPEND contents "${name} ${hash}\n")
    endforeach()
endforeach()

string(SHA256 headers "${contents}")

file(GLOB_RECURSE names RELATIVE ${SOURCE}/vendor/glm ${SOURCE}/vendor/glm/glm/*.hpp ${SOURCE}/vendor/glm/glm/*.inl ${SOURCE}/vendor/glm/glm/*.h)

foreach(name IN LISTS names)
    copy_to_sdk(${SOURCE}/vendor/glm/${name} include/${name})
endforeach()

copy_to_sdk(${SOURCE}/vendor/glm/copying.txt include/glm/copying.txt)

foreach(library IN LISTS libraries)
    cmake_path(GET library FILENAME name)
    copy_to_sdk(${library} lib/${name})
endforeach()

list(TRANSFORM definitions REPLACE "(.+)" "\"\\1\"" OUTPUT_VARIABLE quoted_definitions)
list(JOIN quoted_definitions ", " quoted_definitions)

foreach(name VellumixConfig.cmake BuildScripts.cmake library_build.cpp vscode/c_cpp_properties.json vscode/settings.json)
    configure_file(${SOURCE}/cmake/sdk/${name}.in ${TO}/${name} @ONLY)
    set_property(GLOBAL APPEND PROPERTY SDK_FILES ${name})
endforeach()

get_property(files GLOBAL PROPERTY SDK_FILES)
file(GLOB_RECURSE outdated RELATIVE ${TO} ${TO}/*)
list(REMOVE_ITEM outdated ${files})

foreach(name IN LISTS outdated)
    file(REMOVE ${TO}/${name})
endforeach()
