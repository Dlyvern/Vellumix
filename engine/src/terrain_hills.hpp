#ifndef VLX_ENGINE_TERRAIN_HILLS_HPP
#define VLX_ENGINE_TERRAIN_HILLS_HPP

#include "engine/components/terrain_generator.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>

namespace vlx::engine
{
    class TerrainHills
    {
    public:
        explicit TerrainHills(const components::TerrainGenerator& generator);

        float getHeight(const math::Vec2& place) const;

    private:
        static float getNoise(const math::Vec2& place, uint32_t seed);
        static float getSlopeShare(int32_t column, int32_t row, const math::Vec2& offset, uint32_t seed);
        static uint32_t mix(uint32_t value);

        components::TerrainGenerator m_generator;
        uint32_t m_layerCount{1};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TERRAIN_HILLS_HPP
