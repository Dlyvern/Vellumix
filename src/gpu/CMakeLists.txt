add_library(vellumix_gpu STATIC
    vk/context.cpp
    vk/device.cpp
    vk/vma.cpp
    vk/swapchain.cpp
    vk/texture_pool.cpp
    vk/command_list.cpp
    vk/command_queue.cpp
)
add_library(vellumix::gpu ALIAS vellumix_gpu)

target_include_directories(vellumix_gpu
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(vellumix_gpu
    PUBLIC  vellumix::core vellumix::platform
    PRIVATE volk GPUOpen::VulkanMemoryAllocator
)

# VK_USE_PLATFORM_WIN32_KHR makes vulkan.h include windows.h.
target_compile_definitions(vellumix_gpu PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
