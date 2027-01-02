#ifndef VLX_ENGINE_COMPONENTS_TERRAIN_HPP
#define VLX_ENGINE_COMPONENTS_TERRAIN_HPP

#include <string_view>

namespace vlx::engine::components
{
    struct Terrain
    {
        static constexpr std::string_view k_material = "Terrain";
        static constexpr std::string_view k_steepMaterial = "Terrain Steep";
        static constexpr float k_smallestSize = 1.0f;
        static constexpr float k_largestSize = 4096.0f;
        static constexpr float k_smallestTexture = 0.5f;
        static constexpr float k_largestTexture = 4096.0f;
        static constexpr float k_smallestAngle = 5.0f;
        static constexpr float k_largestAngle = 85.0f;

        float size{2048.0f};
        float textureSize{4.0f};
        float steepAngle{35.0f};

        bool operator==(const Terrain&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_TERRAIN_HPP
