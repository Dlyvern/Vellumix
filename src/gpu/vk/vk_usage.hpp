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
            case BufferUsage::Readback: return VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            case BufferUsage::Storage: return VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        }

        return 0;
    }

    inline BufferUsage fromVkBufferUsage(VkBufferUsageFlags usage)
    {
        switch(usage)
        {
            case VK_BUFFER_USAGE_VERTEX_BUFFER_BIT: return BufferUsage::Vertex;
            case VK_BUFFER_USAGE_INDEX_BUFFER_BIT: return BufferUsage::Index;
            case VK_BUFFER_USAGE_TRANSFER_DST_BIT: return BufferUsage::Readback;
        }
    }
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_VK_USAGE_HPP