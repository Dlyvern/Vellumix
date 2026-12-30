#ifndef VLX_GPU_VK_VK_FORMAT_HPP
#define VLX_GPU_VK_VK_FORMAT_HPP

#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/vertex.hpp"
#include "vellumix/gpu/pipeline.hpp"

#include "volk.h"
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstdint>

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
            case VertexFormat::UInt3: return VK_FORMAT_R32G32B32_UINT;
        }

        return VK_FORMAT_UNDEFINED;
    }

    inline VkCullModeFlags toVkCullMode(gpu::CullMode mode)
    {
        switch(mode)
        {
            case CullMode::None: return VK_CULL_MODE_NONE;
            case CullMode::Back: return VK_CULL_MODE_BACK_BIT;
            case CullMode::Front: return VK_CULL_MODE_FRONT_BIT;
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

            case BlendMode::Tinted:
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_SRC1_COLOR;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                break;

            case BlendMode::AdditiveHighestAlpha:
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.alphaBlendOp = VK_BLEND_OP_MAX;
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
            case Format::RGBA16Sfloat: return VK_FORMAT_R16G16B16A16_SFLOAT;
            case Format::R8Unorm: return VK_FORMAT_R8_UNORM;
            case Format::RG8Unorm: return VK_FORMAT_R8G8_UNORM;
            case Format::R16Sfloat: return VK_FORMAT_R16_SFLOAT;
            case Format::RG16Sfloat: return VK_FORMAT_R16G16_SFLOAT;
            case Format::RG11B10Ufloat: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            case Format::R32Uint: return VK_FORMAT_R32_UINT;
            case Format::R32Sfloat: return VK_FORMAT_R32_SFLOAT;
            case Format::BC1Unorm: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
            case Format::BC1Srgb: return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
            case Format::BC3Unorm: return VK_FORMAT_BC3_UNORM_BLOCK;
            case Format::BC3Srgb: return VK_FORMAT_BC3_SRGB_BLOCK;
            case Format::BC5Unorm: return VK_FORMAT_BC5_UNORM_BLOCK;
            case Format::BC7Unorm: return VK_FORMAT_BC7_UNORM_BLOCK;
            case Format::BC7Srgb: return VK_FORMAT_BC7_SRGB_BLOCK;
            case Format::RG32Sfloat: return VK_FORMAT_R32G32_SFLOAT;
        }

        return VK_FORMAT_UNDEFINED;
    }

    struct FormatBlock
    {
        uint32_t width{1};
        uint32_t height{1};
        uint32_t bytes{0};
    };

    inline FormatBlock getFormatBlock(VkFormat format)
    {
        switch (format)
        {
            case VK_FORMAT_B8G8R8A8_SRGB:
            case VK_FORMAT_R8G8B8A8_SRGB:
            case VK_FORMAT_R8G8B8A8_UNORM:
            case VK_FORMAT_R32_UINT:
            case VK_FORMAT_R32_SFLOAT:
            case VK_FORMAT_R16G16_SFLOAT:
            case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
            case VK_FORMAT_D32_SFLOAT: return {1, 1, 4};
            case VK_FORMAT_R8G8_UNORM:
            case VK_FORMAT_R16_SFLOAT: return {1, 1, 2};
            case VK_FORMAT_R32G32_SFLOAT:
            case VK_FORMAT_R16G16B16A16_SFLOAT: return {1, 1, 8};
            case VK_FORMAT_R8_UNORM: return {1, 1, 1};
            case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
            case VK_FORMAT_BC1_RGBA_SRGB_BLOCK: return {4, 4, 8};
            case VK_FORMAT_BC3_UNORM_BLOCK:
            case VK_FORMAT_BC3_SRGB_BLOCK:
            case VK_FORMAT_BC5_UNORM_BLOCK:
            case VK_FORMAT_BC7_UNORM_BLOCK:
            case VK_FORMAT_BC7_SRGB_BLOCK: return {4, 4, 16};
            default: return {};
        }
    }

    inline VkExtent2D getMipExtent(VkExtent2D extent, uint32_t level)
    {
        return {std::max(1u, extent.width >> level), std::max(1u, extent.height >> level)};
    }

    inline uint64_t getMipSize(VkFormat format, VkExtent2D extent, uint32_t level)
    {
        const FormatBlock block = getFormatBlock(format);
        const VkExtent2D mip = getMipExtent(extent, level);
        const uint64_t blocksX = (mip.width + block.width - 1) / block.width;
        const uint64_t blocksY = (mip.height + block.height - 1) / block.height;
        return blocksX * blocksY * block.bytes;
    }

    inline uint64_t getTextureSize(VkFormat format, VkExtent2D extent, uint32_t mipLevels)
    {
        uint64_t size = 0;
        for (uint32_t level = 0; level < mipLevels; ++level)
            size += getMipSize(format, extent, level);
        return size;
    }

    inline gpu::Format fromVkFormat(VkFormat format)
    {
        switch (format)
        {
            case VK_FORMAT_B8G8R8A8_SRGB: return Format::BGRA8Srgb;
            case VK_FORMAT_D32_SFLOAT: return Format::D32Sfloat;
            case VK_FORMAT_R8G8B8A8_SRGB: return Format::RGBA8Srgb;
            case VK_FORMAT_R8G8B8A8_UNORM: return Format::RGBA8Unorm;
            case VK_FORMAT_R16G16B16A16_SFLOAT: return Format::RGBA16Sfloat;
            case VK_FORMAT_R8_UNORM: return Format::R8Unorm;
            case VK_FORMAT_R8G8_UNORM: return Format::RG8Unorm;
            case VK_FORMAT_R16_SFLOAT: return Format::R16Sfloat;
            case VK_FORMAT_R16G16_SFLOAT: return Format::RG16Sfloat;
            case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return Format::RG11B10Ufloat;
            case VK_FORMAT_R32_UINT: return Format::R32Uint;
            case VK_FORMAT_R32_SFLOAT: return Format::R32Sfloat;
            case VK_FORMAT_R32G32_SFLOAT: return Format::RG32Sfloat;
            case VK_FORMAT_BC1_RGBA_UNORM_BLOCK: return Format::BC1Unorm;
            case VK_FORMAT_BC1_RGBA_SRGB_BLOCK: return Format::BC1Srgb;
            case VK_FORMAT_BC3_UNORM_BLOCK: return Format::BC3Unorm;
            case VK_FORMAT_BC3_SRGB_BLOCK: return Format::BC3Srgb;
            case VK_FORMAT_BC5_UNORM_BLOCK: return Format::BC5Unorm;
            case VK_FORMAT_BC7_UNORM_BLOCK: return Format::BC7Unorm;
            case VK_FORMAT_BC7_SRGB_BLOCK: return Format::BC7Srgb;
            default: return Format::Undefined;
        }
    }

    inline bool isDepthFormat(VkFormat format)
    {
        return format == VK_FORMAT_D32_SFLOAT || format == VK_FORMAT_D16_UNORM || format == VK_FORMAT_D24_UNORM_S8_UINT || format == VK_FORMAT_D32_SFLOAT_S8_UINT;
    }
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_VK_FORMAT_HPP
