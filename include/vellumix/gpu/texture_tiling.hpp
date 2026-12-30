#ifndef VLX_GPU_TEXTURE_TILING_HPP
#define VLX_GPU_TEXTURE_TILING_HPP

#include <algorithm>
#include <cstdint>

namespace vlx::gpu
{
    enum class TextureTiling : uint8_t
    {
        Repeat,
        OnlySideways,
        OnlyUpDown,
        Off
    };

    constexpr bool repeatsSideways(TextureTiling tiling)
    {
        return tiling == TextureTiling::Repeat || tiling == TextureTiling::OnlySideways;
    }

    constexpr bool repeatsUpDown(TextureTiling tiling)
    {
        return tiling == TextureTiling::Repeat || tiling == TextureTiling::OnlyUpDown;
    }

    constexpr TextureTiling makeTiling(bool sideways, bool upDown)
    {
        if(sideways)
            return upDown ? TextureTiling::Repeat : TextureTiling::OnlySideways;

        return upDown ? TextureTiling::OnlyUpDown : TextureTiling::Off;
    }

    constexpr uint32_t getSamplerIndex(TextureTiling tiling)
    {
        switch(tiling)
        {
            case TextureTiling::OnlySideways: return 4;
            case TextureTiling::OnlyUpDown: return 5;
            case TextureTiling::Off: return 1;
            default: return 0;
        }
    }

    constexpr uint32_t addTiling(uint32_t textureIndex, TextureTiling tiling)
    {
        constexpr uint32_t k_firstSamplerBit = 28;
        return textureIndex | getSamplerIndex(tiling) << k_firstSamplerBit;
    }

    constexpr uint32_t addMissingLevels(uint32_t textureIndex, uint32_t levels)
    {
        constexpr uint32_t k_firstLevelBit = 24;
        constexpr uint32_t k_mostLevels = 15;
        return textureIndex | std::min(levels, k_mostLevels) << k_firstLevelBit;
    }
} //namespace vlx::gpu

#endif //VLX_GPU_TEXTURE_TILING_HPP
