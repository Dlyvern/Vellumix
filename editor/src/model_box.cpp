#include "model_box.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/theme.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace vlx::editor
{
    void ModelBox::setModelSize(math::Vec3 size)
    {
        m_modelSize = size;
        requestRedraw();
    }

    void ModelBox::onDraw(ui::Canvas& canvas)
    {
        constexpr float k_margin = 24.0f;
        constexpr float k_thickness = 1.5f;
        constexpr float k_smallest = 0.0001f;
        constexpr size_t k_farthest = 0;

        const ui::Theme& theme = getTheme();
        const math::Vec2 size = getSize();

        canvas.drawRect({}, size, theme.frame, theme.radius);
        canvas.drawBorder({}, size, theme.border, 1.0f, theme.radius);

        const float turn = math::radians(35.0f);
        const float tilt = math::radians(25.0f);

        std::array<math::Vec2, 8> corners;
        math::Vec2 largest(k_smallest);

        for(size_t i = 0; i < corners.size(); ++i)
        {
            const math::Vec3 side(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f);
            const math::Vec3 corner = side * m_modelSize;
            const float depth = corner.x * std::sin(turn) + corner.z * std::cos(turn);

            corners[i] = {corner.x * std::cos(turn) - corner.z * std::sin(turn), depth * std::sin(tilt) - corner.y * std::cos(tilt)};
            largest = {std::max(largest.x, std::abs(corners[i].x)), std::max(largest.y, std::abs(corners[i].y))};
        }

        const math::Vec2 room = size * 0.5f - math::Vec2(k_margin);
        const float scale = std::min(room.x / largest.x, room.y / largest.y);

        const auto drawEdges = [&](bool hidden, ui::Color color)
        {
            for(size_t from = 0; from < corners.size(); ++from)
            {
                for(const size_t axis : {1, 2, 4})
                {
                    const size_t to = from | axis;

                    if(to != from && (from == k_farthest) == hidden)
                        canvas.drawLine(size * 0.5f + corners[from] * scale, size * 0.5f + corners[to] * scale, color, k_thickness);
                }
            }
        };

        drawEdges(true, theme.borderHovered);
        drawEdges(false, theme.accent);
    }
} //namespace vlx::editor
