#ifndef VLX_EDITOR_LINEAR_COLOR_HPP
#define VLX_EDITOR_LINEAR_COLOR_HPP

#include "vellumix/math/math.hpp"
#include "vellumix/ui/color.hpp"

namespace vlx::editor
{
    ui::Color toSrgb(const math::Vec3& linear);
    math::Vec3 toLinear(ui::Color srgb);
} //namespace vlx::editor

#endif //VLX_EDITOR_LINEAR_COLOR_HPP
