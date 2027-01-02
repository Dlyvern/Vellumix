#ifndef VLX_ENGINE_COMPONENTS_TERRAIN_SHAPE_HPP
#define VLX_ENGINE_COMPONENTS_TERRAIN_SHAPE_HPP

#include "vellumix/math/math.hpp"

#include <algorithm>
#include <cstdint>

namespace vlx::engine::components
{
    struct TerrainShape
    {
        enum class Mode : uint8_t
        {
            Add,
            Flat
        };

        static constexpr float k_smallestSize = 1.0f;
        static constexpr float k_largestSize = 4096.0f;
        static constexpr float k_largestHeight = 1000.0f;

        float size{200.0f};
        float height{50.0f};
        float softEdge{1.0f};
        Mode mode{Mode::Add};

        math::Mat4 getPlace(const math::Mat4& world) const
        {
            const float radius = std::clamp(size, k_smallestSize, k_largestSize) * 0.5f;
            const float top = std::clamp(height, -k_largestHeight, k_largestHeight) * math::length(math::Vec3(world[1]));

            math::Mat4 place(1.0f);
            place[0] = math::Vec4(world[0].x, 0.0f, world[0].z, 0.0f) * radius;
            place[1] = math::Vec4(0.0f, top, 0.0f, 0.0f);
            place[2] = math::Vec4(world[2].x, 0.0f, world[2].z, 0.0f) * radius;
            place[3] = world[3];
            return place;
        }

        bool operator==(const TerrainShape&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_TERRAIN_SHAPE_HPP
