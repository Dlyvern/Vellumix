#ifndef VLX_ENGINE_SRGB_HPP
#define VLX_ENGINE_SRGB_HPP

#include <cmath>

namespace vlx::engine
{
    inline float srgbToLinear(float srgb)
    {
        return srgb <= 0.04045f ? srgb / 12.92f : std::pow((srgb + 0.055f) / 1.055f, 2.4f);
    }

    inline float linearToSrgb(float linear)
    {
        return linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
    }
} //namespace vlx::engine

#endif //VLX_ENGINE_SRGB_HPP
