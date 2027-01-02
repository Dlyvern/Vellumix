#include "terrain_hills.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace vlx::engine
{
    TerrainHills::TerrainHills(const components::TerrainGenerator& generator) : m_generator(generator)
    {
        constexpr uint32_t k_maxLayers = 8;
        constexpr float k_smallestBump = 4.0f;

        for(float bump = generator.hillSize * 0.5f; m_layerCount < k_maxLayers && bump >= k_smallestBump; bump *= 0.5f)
            ++m_layerCount;
    }

    float TerrainHills::getHeight(const math::Vec2& place) const
    {
        constexpr float k_layerStrength = 0.45f;
        constexpr float k_contrast = 1.2f;

        math::Vec2 point = place / m_generator.hillSize;
        float strength = 1.0f;
        float allStrength = 0.0f;
        float sum = 0.0f;

        for(uint32_t layer = 0; layer < m_layerCount; ++layer)
        {
            sum += getNoise(point, mix(m_generator.seed + layer * 0x9E3779B9u)) * strength;
            allStrength += strength;
            strength *= k_layerStrength;
            point = math::Vec2(point.x * 0.8f - point.y * 0.6f, point.x * 0.6f + point.y * 0.8f) * 2.0f;
        }

        const float share = std::clamp(0.5f + 0.5f * sum / allStrength * k_contrast, 0.0f, 1.0f);
        const float soft = share * share * (3.0f - 2.0f * share);

        return m_generator.height * soft * (0.5f + 0.5f * soft);
    }

    float TerrainHills::getNoise(const math::Vec2& place, uint32_t seed)
    {
        constexpr float k_largestValue = 0.70710678f;

        const math::Vec2 corner(std::floor(place.x), std::floor(place.y));
        const math::Vec2 offset = place - corner;
        const auto column = static_cast<int32_t>(corner.x);
        const auto row = static_cast<int32_t>(corner.y);

        const auto fade = [](float value) { return value * value * value * (value * (value * 6.0f - 15.0f) + 10.0f); };
        const auto blend = [](float from, float to, float amount) { return from + (to - from) * amount; };

        const float across = fade(offset.x);
        const float back = blend(getSlopeShare(column, row, offset, seed), getSlopeShare(column + 1, row, offset - math::Vec2(1.0f, 0.0f), seed), across);
        const float front = blend(getSlopeShare(column, row + 1, offset - math::Vec2(0.0f, 1.0f), seed), getSlopeShare(column + 1, row + 1, offset - math::Vec2(1.0f, 1.0f), seed), across);

        return blend(back, front, fade(offset.y)) / k_largestValue;
    }

    float TerrainHills::getSlopeShare(int32_t column, int32_t row, const math::Vec2& offset, uint32_t seed)
    {
        constexpr float k_long = 0.92387953f;
        constexpr float k_middle = 0.70710678f;
        constexpr float k_short = 0.38268343f;

        static constexpr std::array<std::array<float, 2>, 16> k_directions
        {{
            {1.0f, 0.0f}, {k_long, k_short}, {k_middle, k_middle}, {k_short, k_long},
            {0.0f, 1.0f}, {-k_short, k_long}, {-k_middle, k_middle}, {-k_long, k_short},
            {-1.0f, 0.0f}, {-k_long, -k_short}, {-k_middle, -k_middle}, {-k_short, -k_long},
            {0.0f, -1.0f}, {k_short, -k_long}, {k_middle, -k_middle}, {k_long, -k_short}
        }};

        const uint32_t hash = mix(static_cast<uint32_t>(column) * 0x85EBCA77u ^ mix(static_cast<uint32_t>(row) * 0xC2B2AE3Du ^ seed));
        const std::array<float, 2>& direction = k_directions[hash >> 28];

        return direction[0] * offset.x + direction[1] * offset.y;
    }

    uint32_t TerrainHills::mix(uint32_t value)
    {
        value = (value ^ value >> 16) * 0x85EBCA6Bu;
        value = (value ^ value >> 13) * 0xC2B2AE35u;
        return value ^ value >> 16;
    }
} //namespace vlx::engine
