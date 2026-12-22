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
            case VertexFormat::UByte4Norm: return VK_FORMAT_R8G8B8A8_UNORM;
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

    inline VkPipelineColorBlendAttachmentState toVkBlendAttachment(gpu::BlendMode mode)
    {
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorBlendOp = VK_BLEND_OP_ADD;
        blend.alphaBlendOp = VK_BLEND_OP_ADD;
        blend.colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT |
            VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT |
            VK_COLOR_COMPONENT_A_BIT;

        switch(mode)
        {
            case BlendMode::Opaque:
                blend.blendEnable = VK_FALSE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
                break;

            case BlendMode::Alpha:
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                break;

            case BlendMode::Premultiplied:
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                break;

            case BlendMode::Additive:
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                break;
        }

        return blend;
    }

    inline VkFormat toVkFormat(gpu::Format format)
    {
        switch (format)
        {
            case Format::Undefined: return VK_FORMAT_UNDEFINED;
            case Format::BGRA8Srgb: return VK_FORMAT_B8G8R8A8_SRGB;
            case Format::D32Sfloat: return VK_FORMAT_D32_SFLOAT;
            case Format::RGBA8Srgb: return VK_FORMAT_R8G8B8A8_SRGB;
            case Format::RGBA8Unorm: return VK_FORMAT_R8G8B8A8_UNORM;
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
            case VK_FORMAT_R8G8B8A8_UNORM: return Format::RGBA8Unorm;
            default: return Format::Undefined;
        }
    }
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_VK_FORMAT_HPP
