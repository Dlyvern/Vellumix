# Vulkan-Headers
set(VULKAN_HEADERS_ENABLE_INSTALL OFF CACHE BOOL "Disable Vulkan-Headers install target" FORCE)
set(VULKAN_HEADERS_ENABLE_TESTS OFF CACHE BOOL "Disable Vulkan-Headers tests" FORCE)
set(VULKAN_HEADERS_ENABLE_MODULE OFF CACHE BOOL "Disable the Vulkan-Hpp C++ module" FORCE)
add_subdirectory(Vulkan-Headers)

# glfw
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "Disable GLFW examples" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "Disable GLFW tests" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "Disable GLFW docs" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "Disable GLFW install target" FORCE)
set(GLFW_LIBRARY_TYPE STATIC CACHE STRING "Build GLFW as a static library" FORCE)
add_subdirectory(glfw)

target_compile_definitions(glfw INTERFACE GLFW_INCLUDE_NONE)

# volk
set(VOLK_INSTALL OFF CACHE BOOL "Disable volk install target" FORCE)
set(VOLK_PULL_IN_VULKAN OFF CACHE BOOL "Vulkan headers come from vendor/Vulkan-Headers" FORCE)
set(VOLK_STATIC_DEFINES VK_NO_PROTOTYPES VK_USE_PLATFORM_WIN32_KHR)
add_subdirectory(volk)

target_link_libraries(volk PUBLIC Vulkan::Headers)
target_link_libraries(volk_headers INTERFACE Vulkan::Headers)

# VulkanMemoryAllocator
set(VMA_ENABLE_INSTALL OFF CACHE BOOL "Disable VMA install target" FORCE)
set(VMA_BUILD_DOCUMENTATION OFF CACHE BOOL "Disable VMA docs" FORCE)
set(VMA_BUILD_SAMPLES OFF CACHE BOOL "Disable VMA samples" FORCE)
add_subdirectory(VulkanMemoryAllocator)

target_link_libraries(VulkanMemoryAllocator INTERFACE Vulkan::Headers)

# stb
add_library(stb_image INTERFACE)
target_include_directories(stb_image INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/stb)


# glm
set(GLM_BUILD_LIBRARY OFF CACHE BOOL "Use glm header-only" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "Disable glm tests" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "Disable glm install target" FORCE)
add_subdirectory(glm)

# ufbx
add_library(ufbx STATIC
    ${CMAKE_CURRENT_LIST_DIR}/ufbx/ufbx.c
)

target_include_directories(ufbx PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/ufbx
)

# meshoptimizer
set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "Disable meshoptimizer demo" FORCE)
set(MESHOPT_BUILD_GLTFPACK OFF CACHE BOOL "Disable gltfpack" FORCE)
set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE BOOL "Build meshoptimizer as a static library" FORCE)
set(MESHOPT_INSTALL OFF CACHE BOOL "Disable meshoptimizer install target" FORCE)
add_subdirectory(meshoptimizer)

# basis_universal
set(BASISU_EXAMPLES OFF CACHE BOOL "Disable basis_universal examples" FORCE)
set(BASISU_OPENCL OFF CACHE BOOL "Disable basis_universal OpenCL support" FORCE)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64")
    set(BASISU_SSE ON CACHE BOOL "Use SSE 4.1 in basis_universal" FORCE)
endif()

block()
    if(MSVC)
        string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
        string(REPLACE "/Ob0" "/Ob2" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
        string(REPLACE "/Od" "/O2" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    else()
        string(APPEND CMAKE_CXX_FLAGS_DEBUG " -O2")
    endif()

    add_subdirectory(basis_universal EXCLUDE_FROM_ALL)

    # jolt
    set(CPP_RTTI_ENABLED ON)
    set(ENABLE_ALL_WARNINGS OFF)
    set(ENABLE_INSTALL OFF)
    set(ENABLE_OBJECT_STREAM OFF)
    set(GENERATE_DEBUG_SYMBOLS OFF)
    set(INTERPROCEDURAL_OPTIMIZATION OFF)
    set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF)
    set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF)
    set(PROFILER_IN_DEBUG_AND_RELEASE OFF)
    set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)
    set(JPH_USE_DX12 OFF)
    set(JPH_USE_VK OFF)
    set(JPH_USE_MTL OFF)
    set(JPH_USE_WGPU OFF)
    set(JPH_USE_CPU_COMPUTE OFF)
    add_subdirectory(jolt/Build jolt EXCLUDE_FROM_ALL)

    # glslang
    set(ENABLE_HLSL OFF)
    set(ENABLE_OPT OFF)
    set(ENABLE_GLSLANG_BINARIES OFF)
    set(ENABLE_RTTI ON)
    set(ENABLE_EXCEPTIONS ON)
    set(GLSLANG_TESTS OFF)
    set(GLSLANG_ENABLE_INSTALL OFF)
    set(BUILD_EXTERNAL OFF)
    add_subdirectory(glslang EXCLUDE_FROM_ALL)
endblock()

target_include_directories(basisu_encoder INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/basis_universal)

# json
set(JSON_BuildTests OFF CACHE BOOL "Disable json tests" FORCE)
set(JSON_Install OFF CACHE BOOL "Disable json install target" FORCE)
add_subdirectory(json)

# doctest
add_library(doctest INTERFACE)
target_include_directories(doctest INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/doctest)
