#ifndef VLX_UI_ICONS_HPP
#define VLX_UI_ICONS_HPP

#include "vellumix/ui/color.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::ui
{
    class Canvas;

    void drawTick(Canvas& canvas, math::Vec2 center, Color color);
    void drawCross(Canvas& canvas, math::Vec2 center, Color color);
    void drawArrowDown(Canvas& canvas, math::Vec2 center, Color color);
    void drawArrowRight(Canvas& canvas, math::Vec2 center, Color color);
} //namespace vlx::ui

#endif //VLX_UI_ICONS_HPP
