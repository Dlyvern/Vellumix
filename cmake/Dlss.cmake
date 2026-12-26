option(VLX_DLSS "Build with NVIDIA DLSS. Downloads files from NVIDIA, their license applies" OFF)

function(vlx_copy_dlss target)
    if(VLX_DLSS)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${VLX_DLSS_RUNTIME} $<TARGET_FILE_DIR:${target}>
            VERBATIM
        )
    endif()
endfunction()

if(NOT VLX_DLSS)
    return()
endif()

if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64")
    message(FATAL_ERROR "VLX_DLSS supports only 64-bit x86 processors for now")
endif()

set(VLX_DLSS_DIR ${PROJECT_SOURCE_DIR}/vendor/dlss)

function(vlx_download_dlss file hash)
    file(DOWNLOAD
        https://raw.githubusercontent.com/NVIDIA/DLSS/9981c6350dc58c0ce21f024fd65e31e851c31689/${file}
        ${VLX_DLSS_DIR}/${file}
        EXPECTED_HASH SHA256=${hash}
        TLS_VERIFY ON
    )
endfunction()

message(STATUS "DLSS 310.9.16 is on, NVIDIA's license applies: ${VLX_DLSS_DIR}/LICENSE.txt")

vlx_download_dlss(LICENSE.txt d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0)
vlx_download_dlss(include/nvsdk_ngx.h dc38e7467cf415379c9d12ae1b6e4a494c453ed92720fb53e92aecb523e7b848)
vlx_download_dlss(include/nvsdk_ngx_defs.h ea23f33497cd274860d1c25a97644fce807dcb0037c594547203343103fad03e)
vlx_download_dlss(include/nvsdk_ngx_defs_vk.h 0a24d0861ace7d6b9362a67b7f08bea1b33ea123c5ce730b19133de8a891d031)
vlx_download_dlss(include/nvsdk_ngx_helpers.h 5bcbadfe7478b802cf6d3aca4dc5ddd7d0889b99726e69c63f9e9bd555f44471)
vlx_download_dlss(include/nvsdk_ngx_helpers_vk.h c192bff72138f12f770db48e12c1d8f712dfc81ea0e8e055ebb27d8dd1b31623)
vlx_download_dlss(include/nvsdk_ngx_params.h 943bc8cc5cdae03b6303016fbad3183636f2335ae27a2d18776798c3b4efabbc)
vlx_download_dlss(include/nvsdk_ngx_vk.h 2d364ce7132881eb669e9498fd570d74cba563b1fbebc82c235f8e1ad2dd8b6d)

add_library(dlss STATIC IMPORTED)

target_include_directories(dlss INTERFACE ${VLX_DLSS_DIR}/include)

if(WIN32)
    set(library_dir lib/Windows_x86_64/x64)
    set(runtime lib/Windows_x86_64/rel/nvngx_dlss.dll)

    vlx_download_dlss(${library_dir}/nvsdk_ngx_d.lib bc43df9ec032004fde681d3e3afd01cde239e03a0125b822e88674c84287f99c)
    vlx_download_dlss(${library_dir}/nvsdk_ngx_d_dbg.lib 3f804d50b0323baa2c4976c4c94e2454c4a3f9c6c04e7d1f2302392d5add0009)
    vlx_download_dlss(${runtime} d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e)

    set_target_properties(dlss PROPERTIES
        IMPORTED_LOCATION ${VLX_DLSS_DIR}/${library_dir}/nvsdk_ngx_d.lib
        IMPORTED_LOCATION_DEBUG ${VLX_DLSS_DIR}/${library_dir}/nvsdk_ngx_d_dbg.lib
    )
else()
    set(library lib/Linux_x86_64/libnvsdk_ngx.a)
    set(runtime lib/Linux_x86_64/rel/libnvidia-ngx-dlss.so.310.9.16)

    vlx_download_dlss(${library} d3c50bb0d9624fc35e502a8e929b8fc1e2b505017ebdb84c0d5b627e11a235df)
    vlx_download_dlss(${runtime} 30982c937afed85c96b8d313323de9a650a2eec6de1bb0f714b21750f4ce98f6)

    set_target_properties(dlss PROPERTIES IMPORTED_LOCATION ${VLX_DLSS_DIR}/${library})
    target_link_libraries(dlss INTERFACE ${CMAKE_DL_LIBS})
endif()

set(VLX_DLSS_RUNTIME ${VLX_DLSS_DIR}/${runtime})
