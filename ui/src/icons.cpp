#include "icons.hpp"

#include "vellumix/ui/canvas.hpp"

namespace vlx::ui
{
    namespace
    {
        constexpr float k_tickThickness = 2.0f;
        constexpr float k_arrowThickness = 1.5f;
        constexpr float k_crossSize = 3.5f;

        void drawCorner(Canvas& canvas, math::Vec2 from, math::Vec2 corner, math::Vec2 to, Color color, float thickness)
        {
            canvas.drawLine(from, corner, color, thickness);
            canvas.drawLine(corner, to, color, thickness);
        }
    } //namespace

    void drawTick(Canvas& canvas, math::Vec2 center, Color color)
    {
        drawCorner(canvas, center + math::Vec2(-4.5f, 0.5f), center + math::Vec2(-1.5f, 3.5f), center + math::Vec2(4.5f, -3.5f), color, k_tickThickness);
    }

    void drawCross(Canvas& canvas, math::Vec2 center, Color color)
    {
        canvas.drawLine(center - k_crossSize, center + k_crossSize, color, k_arrowThickness);
        canvas.drawLine(center + math::Vec2(k_crossSize, -k_crossSize), center + math::Vec2(-k_crossSize, k_crossSize), color, k_arrowThickness);
    }

    void drawArrowDown(Canvas& canvas, math::Vec2 center, Color color, float scale)
    {
        drawCorner(canvas, center + math::Vec2(-4.0f, -2.0f) * scale, center + math::Vec2(0.0f, 2.0f) * scale, center + math::Vec2(4.0f, -2.0f) * scale, color, k_arrowThickness * scale);
    }

    void drawArrowRight(Canvas& canvas, math::Vec2 center, Color color, float scale)
    {
        drawCorner(canvas, center + math::Vec2(-2.0f, -4.0f) * scale, center + math::Vec2(2.0f, 0.0f) * scale, center + math::Vec2(-2.0f, 4.0f) * scale, color, k_arrowThickness * scale);
    }
} //namespace vlx::ui
