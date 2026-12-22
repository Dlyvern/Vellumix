#ifndef VLX_GPU_VK_VK_FORMAT_HPP
#define VLX_GPU_VK_VK_FORMAT_HPP

#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/vertex.hpp"
#include "vellumix/gpu/pipeline.hpp"

#include "volk.h"
#include <vulkan/vulkan_core.h>

namespace vlx::gpu::vk
{
    inline VkFormat  toVkVertexFormat(gpu::VertexFormat format)
    {
        switch(format)
        {
            case VertexFormat::Float2: return VK_FORMAT_R32G32_SFLOAT;
            case VertexFormat::Float3: return VK_FORMAT_R32G32B32_SFLOAT;
            case VertexFormat::Float4: return VK_FORMAT_R32G32B32A32_SFLOAT;
        }

        return VK_FORMAT_UNDEFINED;
    }

    inline VkCullModeFlags toVkCullMode(gpu::CullMode mode)
    {
        switch(mode)
        {
            case CullMode::None: return VK_CULL_MODE_NONE;
            case CullMode::Back: return VK_CULL_MODE_BACK_BIT;
        }

        return VK_CULL_MODE_NONE;
    }

    inline VkFormat toVkFormat(gpu::Format format)
    {
        switch (format)
        {
            case Format::Undefined: return VK_FORMAT_UNDEFINED;
            case Format::BGRA8Srgb: return VK_FORMAT_B8G8R8A8_SRGB;
            case Format::D32Sfloat: return VK_FORMAT_D32_SFLOAT;
            case Format::RGBA8Srgb: return VK_FORMAT_R8G8B8A8_SRGB;
        }

        return VK_FORMAT_UNDEFINED;
    }

    inline gpu::Format fromVkFormat(VkFormat format)
    {
        switch (format)
        {
            case VK_FORMAT_B8G8R8A8_SRGB: return Format::BGRA8Srgb;
            case VK_FORMAT_D32_SFLOAT: return Format::D32Sfloat;
            case VK_FORMAT_R8G8B8A8_SRGB: return Format::RGBA8Srgb;
            default: return Format::Undefined;
        }
    }
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_VK_FORMAT_HPP
