#ifndef VLX_ENGINE_DETAIL_LEVEL_HPP
#define VLX_ENGINE_DETAIL_LEVEL_HPP

#include <cstdint>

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
} //namespace vlx::engine

#endif //VLX_ENGINE_DETAIL_LEVEL_HPP
