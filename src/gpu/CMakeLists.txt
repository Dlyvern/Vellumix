vlx_add_engine_library(vellumix_gpu
    pipeline.cpp
    pipeline_file.cpp
    shader.cpp
    shader_file.cpp
    vk/context.cpp
    vk/device.cpp
    vk/vma.cpp
    vk/background_memory.cpp
    vk/swapchain.cpp
    vk/texture_pool.cpp
    vk/command_list.cpp
    vk/command_queue.cpp
    vk/pipeline_builder.cpp
    vk/pipeline_cache.cpp
    vk/pipeline_pool.cpp
    vk/buffer_pool.cpp
    vk/buffer.cpp
    vk/texture.cpp
    vk/bindless_set.cpp
    vk/uploader.cpp
    vk/deletion_queue.cpp
    vk/range_allocator.cpp
)
add_library(vellumix::gpu ALIAS vellumix_gpu)

if(WIN32)
    target_sources(vellumix_gpu PRIVATE vk/surface_win32.cpp)
else()
    message(FATAL_ERROR "No surface implementation for this platform yet")
endif()

target_include_directories(vellumix_gpu
    PUBLIC  ${PROJECT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(vellumix_gpu
    PUBLIC  vellumix::core vellumix::platform
    PRIVATE volk GPUOpen::VulkanMemoryAllocator
)

if(VLX_DLSS)
    target_sources(vellumix_gpu PRIVATE vk/dlss.cpp)
    target_link_libraries(vellumix_gpu PRIVATE dlss)
else()
    target_sources(vellumix_gpu PRIVATE vk/dlss_missing.cpp)
endif()

# VK_USE_PLATFORM_WIN32_KHR makes vulkan.h include windows.h.
target_compile_definitions(vellumix_gpu PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
