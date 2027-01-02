#ifndef VLX_ENGINE_TERRAIN_SHAPES_HPP
#define VLX_ENGINE_TERRAIN_SHAPES_HPP

#include "terrain_heights.hpp"

#include "engine/components/terrain_shape.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <vector>

namespace vlx::engine
{
    class TerrainShapes
    {
    public:
        void add(const components::TerrainShape& shape, const math::Mat4& place, float groundSize);
        bool isEmpty() const;

        void changeRow(TerrainHeights& heights, uint32_t row) const;

        bool operator==(const TerrainShapes&) const = default;

    private:
        struct Shape
        {
            components::TerrainShape::Mode mode{components::TerrainShape::Mode::Add};
            float area{0.0f};
            math::Vec2 center{0.0f};
            math::Vec2 reach{0.0f};
            math::Vec2 across{0.0f};
            math::Vec2 along{0.0f};
            float height{0.0f};
            float softEdge{0.0f};

            bool isValid() const;
            bool isBefore(const Shape& other) const;
            bool touches(float groundSize) const;
            float change(const math::Vec2& place, float before) const;

            bool operator==(const Shape&) const = default;
        };

        std::vector<Shape> m_shapes;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TERRAIN_SHAPES_HPP
