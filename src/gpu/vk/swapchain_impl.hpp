#ifndef VLX_GPU_VK_SWAPCHAIN_IMPL_HPP
#define VLX_GPU_VK_SWAPCHAIN_IMPL_HPP

#include <memory>
#include <cstdint>
#include <vector>

#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/platform/window.hpp"

#include "volk.h"

#include "texture_pool.hpp"

namespace vlx::gpu
{
    struct SwapchainDependencies
    {
        vk::Context* context{nullptr};
        platform::Window* window{nullptr};
        vk::TexturePool* texturePool{nullptr};
    };

    struct Swapchain::Impl
    {
    public:
        Impl(const SwapchainDependencies& desc, PresentMode presentMode);
        ~Impl();
        Impl(const Impl&) = delete;
        Impl& operator=(const Impl&) = delete;

        VkSwapchainKHR getSwapchain() const;
        VkSurfaceKHR getSurface() const;
        VkExtent2D getExtent() const;
        VkFormat getImageFormat() const;
        const std::vector<TextureHandle>& getImageHandles() const;
        TextureHandle getCurrentImage() const;
        VkSemaphore getCurrentImageReady() const;
        VkSemaphore getCurrentRenderDone() const;

        TextureHandle acquireImage();
        void present();

        void recreateSwapchain();

        void setPresentMode(PresentMode mode);
        PresentMode getPresentMode() const;
        bool isPresentModeSupported(PresentMode mode) const;

    private:
        struct SwapChainSupportDetails
        {
            VkSurfaceCapabilitiesKHR capabilities;
            std::vector<VkSurfaceFormatKHR> formats;
            std::vector<VkPresentModeKHR> presentModes;
        };

        void cleanup();
        void createSwapchain();

        VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR> &availableFormats);
        SwapChainSupportDetails querySwapChainSupport(VkPhysicalDevice device, VkSurfaceKHR surface);
        VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR> &availablePresentModes);
        VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR &capabilities, platform::Window* window);

        uint32_t m_imageIndex{0};
        uint32_t m_frameCounter{0};

        VkExtent2D m_extent;
        VkFormat m_imageFormat{VK_FORMAT_UNDEFINED};
        std::vector<TextureHandle> m_swapchainImageHandles;

        VkSwapchainKHR m_swapchain{VK_NULL_HANDLE};
        VkSurfaceKHR m_surface{VK_NULL_HANDLE};

        SwapchainDependencies m_dependencies;

        std::vector<VkSemaphore> m_imageReady;
        std::vector<VkSemaphore> m_renderDone;
        VkSemaphore m_currentImageReady{VK_NULL_HANDLE};

        PresentMode m_requestedPresentMode{PresentMode::Fifo};
        PresentMode m_activePresentMode{PresentMode::Fifo};
        std::vector<VkPresentModeKHR> m_supportedPresentModes;
        bool m_presentModeDirty{false};
    };
} //namespace vlx::gpu

#endif //VLX_GPU_VK_SWAPCHAIN_IMPL_HPP
