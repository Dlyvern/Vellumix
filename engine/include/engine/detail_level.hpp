#ifndef VLX_ENGINE_DETAIL_LEVEL_HPP
#define VLX_ENGINE_DETAIL_LEVEL_HPP

#include <cstdint>
#include <limits>

namespace vlx::engine
{
    enum class DetailLevel : uint8_t
    {
        Full,
        High,
        Normal,
        Low
    };

    constexpr float getAllowedPixels(DetailLevel level)
    {
        switch(level)
        {
            case DetailLevel::Full: return 0.0f;
            case DetailLevel::High: return 0.5f;
            case DetailLevel::Normal: return 1.0f;
            case DetailLevel::Low: return 2.0f;
        }

        return 1.0f;
    }

    constexpr uint32_t getLargestTextureSide(DetailLevel level)
    {
        switch(level)
        {
            case DetailLevel::Full: return std::numeric_limits<uint32_t>::max();
            case DetailLevel::High: return 2048;
            case DetailLevel::Normal: return 1024;
            case DetailLevel::Low: return 512;
        }

        return std::numeric_limits<uint32_t>::max();
    }
} //namespace vlx::engine

#endif //VLX_ENGINE_DETAIL_LEVEL_HPP
