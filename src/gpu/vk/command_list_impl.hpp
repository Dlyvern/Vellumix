#ifndef VLX_GPU_VK_COMMAND_LIST_IMPL_HPP
#define VLX_GPU_VK_COMMAND_LIST_IMPL_HPP

#include "vellumix/gpu/command_list.hpp"
#include "texture_pool.hpp"

#include "volk.h"

namespace vlx::gpu
{
    struct CommandList::Impl
    {
        VkCommandBuffer commandBuffer{VK_NULL_HANDLE};
        vk::TexturePool* texturePool{nullptr};
    };

} //namespace vlx::gpu

#endif //VLX_GPU_VK_COMMAND_LIST_IMPL_HPP