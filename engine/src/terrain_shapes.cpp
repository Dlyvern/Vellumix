#include "terrain_shapes.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace vlx::engine
{
    void TerrainShapes::add(const components::TerrainShape& shape, const math::Mat4& place, float groundSize)
    {
        using Mode = components::TerrainShape::Mode;

        const math::Vec2 right(place[0].x, place[0].z);
        const math::Vec2 front(place[2].x, place[2].z);
        const float area = right.x * front.y - front.x * right.y;

        Shape added;
        added.mode = shape.mode;
        added.area = std::abs(area);
        added.center = {place[3].x, place[3].z};
        added.reach = {std::sqrt(right.x * right.x + front.x * front.x), std::sqrt(right.y * right.y + front.y * front.y)};
        added.across = math::Vec2(front.y, -right.y) / area;
        added.along = math::Vec2(-front.x, right.x) / area;
        added.height = shape.mode == Mode::Flat ? place[3].y + place[1].y : place[1].y;
        added.softEdge = std::clamp(shape.softEdge, 0.0f, 1.0f);

        const bool changesNothing = added.mode == Mode::Add && added.height == 0.0f;

        if(!added.isValid() || changesNothing || !added.touches(groundSize))
            return;

        const auto isBefore = [](const Shape& first, const Shape& second) { return first.isBefore(second); };
        m_shapes.insert(std::ranges::upper_bound(m_shapes, added, isBefore), added);
    }

    bool TerrainShapes::isEmpty() const
    {
        return m_shapes.empty();
    }

    void TerrainShapes::changeRow(TerrainHeights& heights, uint32_t row) const
    {
        const float z = heights.getPlace(0, row).y;

        for(const Shape& shape : m_shapes)
        {
            if(std::abs(z - shape.center.y) >= shape.reach.y)
                continue;

            const uint32_t first = heights.findColumn(shape.center.x - shape.reach.x);
            const uint32_t last = std::min(heights.findColumn(shape.center.x + shape.reach.x) + 1, heights.getPointsPerSide() - 1);

            for(uint32_t column = first; column <= last; ++column)
                heights.set(column, row, shape.change(heights.getPlace(column, row), heights.get(column, row)));
        }
    }

    bool TerrainShapes::Shape::isValid() const
    {
        constexpr float k_smallestWidth = 0.1f;

        const std::array values{area, center.x, center.y, reach.x, reach.y, height, softEdge};
        return area > k_smallestWidth * std::max(reach.x, reach.y) && std::ranges::all_of(values, [](float value) { return std::isfinite(value); });
    }

    bool TerrainShapes::Shape::isBefore(const Shape& other) const
    {
        if(mode != other.mode)
            return mode < other.mode;

        const auto getValues = [](const Shape& shape)
        {
            return std::array{-shape.area, shape.center.x, shape.center.y, shape.height, shape.softEdge, shape.across.x, shape.across.y, shape.along.x, shape.along.y};
        };

        return getValues(*this) < getValues(other);
    }

    bool TerrainShapes::Shape::touches(float groundSize) const
    {
        const float half = groundSize * 0.5f;
        return std::abs(center.x) < half + reach.x && std::abs(center.y) < half + reach.y;
    }

    float TerrainShapes::Shape::change(const math::Vec2& place, float before) const
    {
        const math::Vec2 offset = place - center;
        const math::Vec2 point = across * offset.x + along * offset.y;
        const float inside = 1.0f - std::sqrt(point.x * point.x + point.y * point.y);

        if(inside <= 0.0f)
            return before;

        const float share = inside < softEdge ? inside / softEdge : 1.0f;
        const float strength = share * share * (3.0f - 2.0f * share);

        if(mode == components::TerrainShape::Mode::Flat)
            return before * (1.0f - strength) + height * strength;

        return before + height * strength;
    }
} //namespace vlx::engine
