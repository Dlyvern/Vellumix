#ifndef VLX_GPU_VK_SURFACE_HPP
#define VLX_GPU_VK_SURFACE_HPP

#include <cstdint>

#include "volk.h"

#include "vellumix/platform/window.hpp"

namespace vlx::gpu::vk
{
    const char* platformSurfaceExtension();
    bool canPresent(VkPhysicalDevice physicalDevice, uint32_t queueFamily);
    VkSurfaceKHR createSurface(VkInstance instance, const platform::NativeWindowHandle& window);
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_SURFACE_HPP
