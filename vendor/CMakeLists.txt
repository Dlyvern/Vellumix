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

# imgui
add_library(imgui STATIC
    ${CMAKE_CURRENT_LIST_DIR}/imgui/imgui.cpp
    ${CMAKE_CURRENT_LIST_DIR}/imgui/imgui_demo.cpp
    ${CMAKE_CURRENT_LIST_DIR}/imgui/imgui_draw.cpp
    ${CMAKE_CURRENT_LIST_DIR}/imgui/imgui_tables.cpp
    ${CMAKE_CURRENT_LIST_DIR}/imgui/imgui_widgets.cpp
    ${CMAKE_CURRENT_LIST_DIR}/imgui/misc/cpp/imgui_stdlib.cpp
)

target_include_directories(imgui PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/imgui
    ${CMAKE_CURRENT_LIST_DIR}/imgui/misc/cpp
)

target_compile_definitions(imgui PUBLIC
    "ImTextureID_Invalid=((ImTextureID)-1)"
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS
)

# imguizmo
add_library(imguizmo STATIC
    ${CMAKE_CURRENT_LIST_DIR}/imguizmo/src/ImGuizmo.cpp
)

target_include_directories(imguizmo PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/imguizmo/src
)

target_link_libraries(imguizmo PUBLIC imgui)

# ufbx
add_library(ufbx STATIC
    ${CMAKE_CURRENT_LIST_DIR}/ufbx/ufbx.c
)

target_include_directories(ufbx PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/ufbx
)

# json
set(JSON_BuildTests OFF CACHE BOOL "Disable json tests" FORCE)
set(JSON_Install OFF CACHE BOOL "Disable json install target" FORCE)
add_subdirectory(json)
