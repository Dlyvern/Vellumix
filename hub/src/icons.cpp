#include "icons.hpp"

#include <cmath>

namespace vlx::folio::icons
{
    void drawMore(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        constexpr float k_dotSize = 3.0f;
        const float step = size * 0.36f;

        for(int i = -1; i <= 1; ++i)
        {
            const math::Vec2 dot = center + math::Vec2(step * static_cast<float>(i), 0.0f);
            canvas.drawRect(dot - k_dotSize * 0.5f, math::Vec2(k_dotSize), color, k_dotSize * 0.5f);
        }
    }

    void drawCross(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        constexpr float k_thickness = 1.5f;
        const float half = size * 0.32f;

        canvas.drawLine(center - half, center + half, color, k_thickness);
        canvas.drawLine(center + math::Vec2(half, -half), center + math::Vec2(-half, half), color, k_thickness);
    }

    void drawGear(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        constexpr int k_teeth = 8;
        constexpr float k_ringThickness = 2.0f;
        constexpr float k_toothThickness = 2.2f;

        const float ring = size * 0.36f;
        const float inner = size * 0.33f;
        const float outer = size * 0.44f;

        canvas.drawBorder(center - ring, math::Vec2(ring * 2.0f), color, k_ringThickness, ring);

        for(int i = 0; i < k_teeth; ++i)
        {
            const float angle = 2.0f * math::k_pi * static_cast<float>(i) / static_cast<float>(k_teeth);
            const math::Vec2 direction(std::cos(angle), std::sin(angle));
            canvas.drawLine(center + direction * inner, center + direction * outer, color, k_toothThickness);
        }
    }
} //namespace vlx::folio::icons
