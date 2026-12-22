#ifndef VLX_GPU_VK_VK_USAGE_HPP
#define VLX_GPU_VK_VK_USAGE_HPP

#include "volk.h"

#include "vellumix/gpu/buffer.hpp"

namespace vlx::gpu::vk
{
    inline VkBufferUsageFlags toVkBufferUsage(BufferUsage usage)
    {
        switch(usage)
        {
            case BufferUsage::Vertex: return VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
            case BufferUsage::Index: return VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        }

        return 0;
    }

    inline BufferUsage fromVkBufferUsage(VkBufferUsageFlags usage)
    {
        switch(usage)
        {
            case VK_BUFFER_USAGE_VERTEX_BUFFER_BIT: return BufferUsage::Vertex;
            case VK_BUFFER_USAGE_INDEX_BUFFER_BIT: return BufferUsage::Index;
        }
    }
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_VK_USAGE_HPP