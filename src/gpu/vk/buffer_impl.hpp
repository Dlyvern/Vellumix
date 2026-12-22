#ifndef VLX_GPU_VK_BUFFER_IMPL_HPP
#define VLX_GPU_VK_BUFFER_IMPL_HPP

#include "buffer_pool.hpp"

namespace vlx::gpu
{
    struct Buffer::Impl
    {
        vk::BufferPool* pool{nullptr};
        BufferHandle handle;
    };

} //namespace vlx::gpu

#endif //VLX_GPU_VK_BUFFER_IMPL_HPP