#ifndef VLX_ENGINE_JITTER_HPP
#define VLX_ENGINE_JITTER_HPP

#include "vellumix/math/math.hpp"

#include <cstdint>

namespace vlx::engine
{
    inline math::Vec2 getPixelShift(uint32_t frame, uint32_t shiftCount)
    {
        const auto halton = [](uint32_t index, uint32_t base)
        {
            float result = 0.0f;
            float fraction = 1.0f;

            for(; index > 0; index /= base)
            {
                fraction /= static_cast<float>(base);
                result += fraction * static_cast<float>(index % base);
            }

            return result;
        };

        const uint32_t index = frame % shiftCount + 1;
        return math::Vec2(halton(index, 2), halton(index, 3)) - 0.5f;
    }
} //namespace vlx::engine

#endif //VLX_ENGINE_JITTER_HPP
