#include "vellumix/gpu/swapchain.hpp"
#include "swapchain_impl.hpp"

#include "device_impl.hpp"
#include "surface.hpp"

#include "context.hpp"
#include "vellumix/core/log.hpp"
#include "vk_errors.hpp"
#include "vk_format.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace vlx::gpu
{
    namespace
    {
        VkPresentModeKHR toVkPresentMode(PresentMode mode)
        {
            switch(mode)
            {
                case PresentMode::Fifo: return VK_PRESENT_MODE_FIFO_KHR;
                case PresentMode::Mailbox: return VK_PRESENT_MODE_MAILBOX_KHR;
                case PresentMode::Immediate: return VK_PRESENT_MODE_IMMEDIATE_KHR;
            }

            return VK_PRESENT_MODE_FIFO_KHR;
        }

        const char* presentModeName(PresentMode mode)
        {
            switch(mode)
            {
                case PresentMode::Fifo: return "Fifo";
                case PresentMode::Mailbox: return "Mailbox";
                case PresentMode::Immediate: return "Immediate";
            }

            return "Unknown";
        }
    }

    std::unique_ptr<Swapchain> Swapchain::create(Device& device, platform::Window& window, const SwapchainDesc& swapchainDesc)
    {
        SwapchainDependencies desc;
        desc.context = device.impl().context.get();
        desc.texturePool = device.impl().texturePool.get();
        desc.window = &window;

        try
        {
            auto impl = std::make_unique<Impl>(desc, swapchainDesc.presentMode);

            return std::unique_ptr<Swapchain>(new Swapchain(std::move(impl)));
        }
        catch (const std::exception& ex)
        {
            VLX_ERROR("Got exception while creating vk swapchain: {}", ex.what());
            return nullptr;
        }
    }

    Swapchain::Swapchain(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

    Swapchain::~Swapchain() = default;

    TextureHandle Swapchain::acquireImage()
    {
        return m_impl->acquireImage();
    }

    void Swapchain::present()
    {
        return m_impl->present();
    }

    void Swapchain::setPresentMode(PresentMode mode)
    {
        m_impl->setPresentMode(mode);
    }

    PresentMode Swapchain::getPresentMode() const
    {
        return m_impl->getPresentMode();
    }

    bool Swapchain::isPresentModeSupported(PresentMode mode) const
    {
        return m_impl->isPresentModeSupported(mode);
    }

    void Swapchain::Impl::setPresentMode(PresentMode mode)
    {
        if(mode == m_requestedPresentMode)
            return;

        m_requestedPresentMode = mode;
        m_presentModeDirty = true;
    }

    PresentMode Swapchain::Impl::getPresentMode() const
    {
        return m_activePresentMode;
    }

    bool Swapchain::Impl::isPresentModeSupported(PresentMode mode) const
    {
        if(mode == PresentMode::Fifo)
            return true;

        return std::find(m_supportedPresentModes.begin(), m_supportedPresentModes.end(), toVkPresentMode(mode)) != m_supportedPresentModes.end();
    }

    void Swapchain::Impl::present()
    {
        VkSemaphore renderDone = m_renderDone[m_imageIndex];

        VkPresentInfoKHR presentInfo{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &renderDone;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &m_swapchain;
        presentInfo.pImageIndices = &m_imageIndex;

        VkResult result = vkQueuePresentKHR(m_dependencies.context->getQueue(), &presentInfo);

        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
        {
            recreateSwapchain();
            return;
        } 
        else if (result != VK_SUCCESS) 
        {
            VLX_ERROR("Failed to present swap chain image: {}", vk::vkResultToString(result));
            return;
        }
    }

    TextureHandle Swapchain::Impl::getCurrentImage() const
    {
        return m_swapchainImageHandles[m_imageIndex];
    }

    VkSemaphore Swapchain::Impl::getCurrentImageReady() const
    {
        return m_currentImageReady;
    }

    Swapchain::Impl& Swapchain::impl()
    {
        return *m_impl;
    }

    VkSemaphore Swapchain::Impl::getCurrentRenderDone() const
    {
        return m_renderDone[m_imageIndex];
    }

    void Swapchain::Impl::recreateSwapchain()
    {
        vkDeviceWaitIdle(m_dependencies.context->getDevice());
        cleanup();

        try
        {
            createSwapchain();
        }
        catch (const std::exception& ex)
        {
            VLX_ERROR("Failed to recreate swapchain: {}", ex.what());
            cleanup();
        }
    }

    TextureHandle Swapchain::Impl::acquireImage()
    {
        uint32_t width{0}, height{0};

        m_dependencies.window->framebufferSize(width, height);

        if(width == 0 || height == 0)
            return {};

        if(m_presentModeDirty)
        {
            m_presentModeDirty = false;
            recreateSwapchain();
        }

        if (!m_swapchain)
        {
            recreateSwapchain();
            return {};
        }

        VkSemaphore semaphore = m_imageReady[m_frameCounter % m_imageReady.size()];

        VkResult result = vkAcquireNextImageKHR(m_dependencies.context->getDevice(),
        m_swapchain, UINT64_MAX, semaphore, VK_NULL_HANDLE, &m_imageIndex);

        if (result == VK_ERROR_OUT_OF_DATE_KHR)
        {
            recreateSwapchain();
            return {};
        }

        if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) 
        {
            VLX_ERROR("Failed to acquire swapchain image: {}", vk::vkResultToString(result));
            return {};
        }

        m_currentImageReady = semaphore;
        ++m_frameCounter;

        return m_swapchainImageHandles[m_imageIndex];
    }

    VkSwapchainKHR Swapchain::Impl::getSwapchain() const
    {
        return m_swapchain;
    }

    VkSurfaceKHR Swapchain::Impl::getSurface() const
    {
        return m_surface;
    }

    VkExtent2D Swapchain::Impl::getExtent() const
    {
        return m_extent;
    }

    VkFormat Swapchain::Impl::getImageFormat() const
    {
        return m_imageFormat;
    }

    const std::vector<TextureHandle>& Swapchain::Impl::getImageHandles() const
    {
        return m_swapchainImageHandles;
    }

    Swapchain::Impl::~Impl()
    {
        vkDeviceWaitIdle(m_dependencies.context->getDevice());

        cleanup();

        if(m_surface)
            vkDestroySurfaceKHR(m_dependencies.context->getInstance(), m_surface, nullptr);

        for(const auto& semaphore : m_imageReady)
            if(semaphore)
                vkDestroySemaphore(m_dependencies.context->getDevice(), semaphore, nullptr);

        for(const auto& semaphore : m_renderDone)
            if(semaphore)
                vkDestroySemaphore(m_dependencies.context->getDevice(), semaphore, nullptr);
    }

    void Swapchain::Impl::cleanup()
    {
        for (const auto& handle : m_swapchainImageHandles)
            m_dependencies.texturePool->destroy(handle);

        m_swapchainImageHandles.clear();

        if (m_swapchain)
        {
            vkDestroySwapchainKHR(m_dependencies.context->getDevice(), m_swapchain, nullptr);
            m_swapchain = VK_NULL_HANDLE;
        }
    }

    void Swapchain::Impl::createSwapchain()
    {
        SwapChainSupportDetails swapChainSupport = querySwapChainSupport(m_dependencies.context->getPhysicalDevice(), m_surface);
        VkSurfaceFormatKHR surfaceFormat = chooseSwapSurfaceFormat(swapChainSupport.formats);
        VkPresentModeKHR presentMode = chooseSwapPresentMode(swapChainSupport.presentModes);
        VkExtent2D extent = chooseSwapExtent(swapChainSupport.capabilities, m_dependencies.window);

        uint32_t imageCount = swapChainSupport.capabilities.minImageCount + 1;

        if (swapChainSupport.capabilities.maxImageCount > 0 && imageCount > swapChainSupport.capabilities.maxImageCount)
            imageCount = swapChainSupport.capabilities.maxImageCount;

        VkSwapchainCreateInfoKHR swapchainCI{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};

        swapchainCI.surface = m_surface;
        swapchainCI.minImageCount = imageCount;
        swapchainCI.imageFormat = surfaceFormat.format;
        swapchainCI.imageColorSpace = surfaceFormat.colorSpace;
        swapchainCI.imageExtent = extent;
        swapchainCI.imageArrayLayers = 1;
        swapchainCI.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        swapchainCI.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;

        swapchainCI.preTransform = swapChainSupport.capabilities.currentTransform;
        swapchainCI.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        swapchainCI.presentMode = presentMode;
        swapchainCI.clipped = VK_TRUE;
        swapchainCI.oldSwapchain = m_swapchain;

        if(VkResult result = vkCreateSwapchainKHR(m_dependencies.context->getDevice(), &swapchainCI, nullptr, &m_swapchain); result != VK_SUCCESS)
            throw std::runtime_error("Failed to create swapchain: " + vk::vkResultToString(result));

        uint32_t swapchainCount;
        if(VkResult result = vkGetSwapchainImagesKHR(m_dependencies.context->getDevice(), m_swapchain, &swapchainCount, nullptr); result != VK_SUCCESS)
            throw std::runtime_error("Failed to get swapchain images: " + vk::vkResultToString(result));

        std::vector<VkImage> images(swapchainCount);

        if(VkResult result = vkGetSwapchainImagesKHR(m_dependencies.context->getDevice(), m_swapchain, &swapchainCount, images.data()); result != VK_SUCCESS)
            throw std::runtime_error("Failed to get swapchain images: " + vk::vkResultToString(result));

        m_imageFormat = surfaceFormat.format;
        m_extent = extent;

        m_swapchainImageHandles.resize(images.size());

        for(int index = 0; index < images.size(); ++index)
        {
            auto& image = images[index];

            vk::TextureInfo textureInfo{};
            textureInfo.extent = m_extent;
            textureInfo.format = m_imageFormat;
            textureInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

            auto handle = m_dependencies.texturePool->adopt(image, textureInfo);

            if(!handle.valid())
                throw std::runtime_error("Failed to get swapchain image view");

            m_swapchainImageHandles[index] = handle;
        }

        VkSemaphoreCreateInfo semaphoreCI{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};

        while (m_renderDone.size() < images.size())
        {
            VkSemaphore semaphore{VK_NULL_HANDLE};

            if (VkResult result = vkCreateSemaphore(m_dependencies.context->getDevice(), &semaphoreCI, nullptr, &semaphore); result != VK_SUCCESS)
                throw std::runtime_error("Failed to create semaphore: " + vk::vkResultToString(result));

            m_renderDone.push_back(semaphore);
        }
    }

    VkExtent2D Swapchain::Impl::chooseSwapExtent(const VkSurfaceCapabilitiesKHR &capabilities, platform::Window* window)
    {
        if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max())
            return capabilities.currentExtent;

        uint32_t width, height;

        window->framebufferSize(width, height);

        VkExtent2D actualExtent{width, height};

        actualExtent.width = std::clamp(actualExtent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);

        actualExtent.height = std::clamp(actualExtent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);

        return actualExtent;
    }

    Format Swapchain::getImageFormat() const
    {
        return vk::fromVkFormat(m_impl->getImageFormat());
    }

    Extent2D Swapchain::getExtent() const
    {
        const auto& extent = m_impl->getExtent();

        return {.width = extent.width, .height = extent.height};
    }

    VkPresentModeKHR Swapchain::Impl::chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes)
    {
        m_supportedPresentModes = availablePresentModes;

        if(isPresentModeSupported(m_requestedPresentMode))
        {
            m_activePresentMode = m_requestedPresentMode;
            return toVkPresentMode(m_activePresentMode);
        }

        VLX_WARN("Present mode {} is not supported, using Fifo", presentModeName(m_requestedPresentMode));

        m_requestedPresentMode = PresentMode::Fifo;
        m_activePresentMode = PresentMode::Fifo;

        return VK_PRESENT_MODE_FIFO_KHR;
    }

    VkSurfaceFormatKHR Swapchain::Impl::chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR> &availableFormats)
    {
        for (const auto &availableFormat : availableFormats)
            if (availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB && availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                return availableFormat;

        return availableFormats[0];
    }

    Swapchain::Impl::SwapChainSupportDetails Swapchain::Impl::querySwapChainSupport(VkPhysicalDevice device, VkSurfaceKHR surface)
    {
        SwapChainSupportDetails details;

        if(VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &details.capabilities); result != VK_SUCCESS)
            throw std::runtime_error("Failed to get physical device surface capabilities: " + vk::vkResultToString(result));

        uint32_t formatCount{0};

        if(VkResult result = vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, nullptr); result != VK_SUCCESS)
            throw std::runtime_error("Failed to get physical device surface formats: " + vk::vkResultToString(result));

        if (formatCount != 0)
        {
            details.formats.resize(formatCount);
            if(VkResult result = vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, details.formats.data()); result != VK_SUCCESS)
                throw std::runtime_error("Failed to get physical device surface formats: " + vk::vkResultToString(result));
        }

        uint32_t presentModeCount{0};

        if(VkResult result = vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount, nullptr); result != VK_SUCCESS)
            throw std::runtime_error("Failed to get physical device surface present modes: " + vk::vkResultToString(result));

        if (presentModeCount != 0)
        {
            details.presentModes.resize(presentModeCount);
            if(VkResult result = vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount, details.presentModes.data()); result != VK_SUCCESS)
                throw std::runtime_error("Failed to get physical device surface present modes: " + vk::vkResultToString(result));
        }

        return details;
    }

    Swapchain::Impl::Impl(const SwapchainDependencies& desc, PresentMode presentMode) :
    m_dependencies(desc), m_requestedPresentMode(presentMode)
    {
        try 
        {
            m_surface = vk::createSurface(m_dependencies.context->getInstance(),
                desc.window->nativeHandle());

            createSwapchain();

            VkSemaphoreCreateInfo semaphoreCI{
                VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};

            m_imageReady.resize(m_swapchainImageHandles.size());

            for(VkSemaphore& semaphore : m_imageReady)
                if(VkResult result =
                        vkCreateSemaphore(m_dependencies.context->getDevice(),
                            &semaphoreCI, nullptr, &semaphore);
                    result != VK_SUCCESS)
                    throw std::runtime_error("Failed to create semaphore: " +
                                             vk::vkResultToString(result));
        }
        catch (...) 
        {
            cleanup();

            if(m_surface)
                vkDestroySurfaceKHR(m_dependencies.context->getInstance(), m_surface, nullptr);

            for(const auto& semaphore : m_imageReady)
                if(semaphore)
                    vkDestroySemaphore(m_dependencies.context->getDevice(), semaphore, nullptr);

            for(const auto& semaphore : m_renderDone)
                if(semaphore)
                    vkDestroySemaphore(m_dependencies.context->getDevice(), semaphore, nullptr);

            throw;
        }
    }
} //namespace vlx::gpu