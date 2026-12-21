#ifndef VLX_GPU_VK_DEVICE_IMPL_HPP
#define VLX_GPU_VK_DEVICE_IMPL_HPP

#include <memory>

#include "vellumix/gpu/device.hpp"

#include "context.hpp"
#include "texture_pool.hpp"

namespace vlx::gpu
{
    struct Device::Impl
    {
        std::unique_ptr<vk::Context> context{nullptr};
        std::unique_ptr<vk::TexturePool> texturePool{nullptr};
    };
} //namespace vlx::gpu

#endif //VLX_GPU_VK_DEVICE_IMPL_HPP
