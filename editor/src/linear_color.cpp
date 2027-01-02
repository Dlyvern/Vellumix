#include "linear_color.hpp"

#include "engine/srgb.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vlx::editor
{
    ui::Color toSrgb(const math::Vec3& linear)
    {
        const auto convert = [](float channel)
        {
            return static_cast<uint8_t>(std::lround(std::clamp(engine::linearToSrgb(channel), 0.0f, 1.0f) * 255.0f));
        };

        return {convert(linear.x), convert(linear.y), convert(linear.z)};
    }

    math::Vec3 toLinear(ui::Color srgb)
    {
        const auto convert = [](uint8_t channel) { return engine::srgbToLinear(static_cast<float>(channel) / 255.0f); };

        return {convert(srgb.r), convert(srgb.g), convert(srgb.b)};
    }
} //namespace vlx::editor
