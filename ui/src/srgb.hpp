#ifndef VLX_UI_SRGB_HPP
#define VLX_UI_SRGB_HPP

#include "vellumix/math/math.hpp"

namespace vlx::ui
{
    inline math::Vec3 toLinear(math::Vec3 color)
    {
        return glm::mix(color / 12.92f, glm::pow((color + 0.055f) / 1.055f, math::Vec3(2.4f)), glm::step(math::Vec3(0.04045f), color));
    }

    inline math::Vec3 toSrgb(math::Vec3 color)
    {
        return glm::mix(color * 12.92f, 1.055f * glm::pow(color, math::Vec3(1.0f / 2.4f)) - 0.055f, glm::step(math::Vec3(0.0031308f), color));
    }
} //namespace vlx::ui

#endif //VLX_UI_SRGB_HPP
