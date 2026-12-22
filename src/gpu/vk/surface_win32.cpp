#include "surface.hpp"

#include "vk_errors.hpp"

#include <stdexcept>

namespace vlx::gpu::vk
{
    const char* platformSurfaceExtension()
    {
        return VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
    }

    bool canPresent(VkPhysicalDevice physicalDevice, uint32_t queueFamily)
    {
        return vkGetPhysicalDeviceWin32PresentationSupportKHR(physicalDevice, queueFamily) == VK_TRUE;
    }

    VkSurfaceKHR createSurface(VkInstance instance, const platform::NativeWindowHandle& window)
    {
        VkWin32SurfaceCreateInfoKHR surfaceCI{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        surfaceCI.hwnd = static_cast<HWND>(window.hwnd);
        surfaceCI.hinstance = static_cast<HINSTANCE>(window.hinstance);

        VkSurfaceKHR surface{VK_NULL_HANDLE};

        if(VkResult result = vkCreateWin32SurfaceKHR(instance, &surfaceCI, nullptr, &surface); result != VK_SUCCESS)
            throw std::runtime_error("Failed to create surface: " + vkResultToString(result));

        return surface;
    }
} //namespace vlx::gpu::vk
