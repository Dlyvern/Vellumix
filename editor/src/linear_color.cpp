#include "linear_color.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vlx::editor
{
    ui::Color toSrgb(const math::Vec3& linear)
    {
        const auto convert = [](float channel)
        {
            const float value = channel <= 0.0031308f ? channel * 12.92f : 1.055f * std::pow(channel, 1.0f / 2.4f) - 0.055f;
            return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
        };

        return {convert(linear.x), convert(linear.y), convert(linear.z)};
    }

    math::Vec3 toLinear(ui::Color srgb)
    {
        const auto convert = [](uint8_t channel)
        {
            const float value = static_cast<float>(channel) / 255.0f;
            return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
        };

        return {convert(srgb.r), convert(srgb.g), convert(srgb.b)};
    }
} //namespace vlx::editor
