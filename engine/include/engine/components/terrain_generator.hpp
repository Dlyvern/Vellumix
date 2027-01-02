#ifndef VLX_ENGINE_COMPONENTS_TERRAIN_GENERATOR_HPP
#define VLX_ENGINE_COMPONENTS_TERRAIN_GENERATOR_HPP

#include <cstdint>

namespace vlx::engine::components
{
    struct TerrainGenerator
    {
        static constexpr float k_largestHeight = 1000.0f;
        static constexpr float k_smallestHill = 10.0f;
        static constexpr float k_largestHill = 5000.0f;

        float height{60.0f};
        float hillSize{400.0f};
        uint32_t seed{1};

        bool operator==(const TerrainGenerator&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_TERRAIN_GENERATOR_HPP
