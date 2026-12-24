#ifndef VLX_GPU_SWAPCHAIN_HPP
#define VLX_GPU_SWAPCHAIN_HPP

#include <memory>

#include "device.hpp"
#include "texture.hpp"
#include "vellumix/gpu/format.hpp"

namespace vlx::platform
{
    class Window;
} //namespace vlx::platform

namespace vlx::gpu
{
    enum class PresentMode
    {
        Fifo,
        Mailbox,
        Immediate
    };

    struct SwapchainDesc
    {
        PresentMode presentMode{PresentMode::Fifo};
    };

    class Swapchain
    {
    public:
        static std::unique_ptr<Swapchain> create(Device& device, platform::Window& window, const SwapchainDesc& desc = {});
        ~Swapchain();
        Swapchain(const Swapchain&) = delete;
        Swapchain& operator=(const Swapchain&) = delete;

        TextureHandle acquireImage();
        void present();

        Format getImageFormat() const;
        Extent2D getExtent() const;

        void setPresentMode(PresentMode mode);
        PresentMode getPresentMode() const;
        bool isPresentModeSupported(PresentMode mode) const;

        struct Impl;

        Impl& impl();
    private:
        explicit Swapchain(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::gpu

#endif //VLX_GPU_SWAPCHAIN_HPP