#ifndef VLX_UI_ICON_FUNCTION_HPP
#define VLX_UI_ICON_FUNCTION_HPP

#include "color.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::ui
{
    class Canvas;

    using IconFunction = void (*)(Canvas& canvas, math::Vec2 center, float size, Color color);
} //namespace vlx::ui

#endif //VLX_UI_ICON_FUNCTION_HPP
