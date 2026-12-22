#ifndef VLX_GPU_VK_COMMAND_LIST_IMPL_HPP
#define VLX_GPU_VK_COMMAND_LIST_IMPL_HPP

#include "vellumix/gpu/command_list.hpp"
#include "texture_pool.hpp"
#include "pipeline_pool.hpp"
#include "buffer_pool.hpp"
#include "bindless_set.hpp"

#include "volk.h"

namespace vlx::gpu
{
    struct CommandList::Impl
    {
        VkCommandBuffer commandBuffer{VK_NULL_HANDLE};
        VkPipelineLayout pipelineLayout{VK_NULL_HANDLE};
        vk::TexturePool* texturePool{nullptr};
        vk::PipelinePool* pipelinePool{nullptr};
        vk::BufferPool* bufferPool{nullptr};
        vk::BindlessSet* bindlessSet{nullptr};
        bool pipelineBound{false};
    };

} //namespace vlx::gpu

#endif //VLX_GPU_VK_COMMAND_LIST_IMPL_HPP