#ifndef VLX_ENGINE_PROBE_LIGHT_HPP
#define VLX_ENGINE_PROBE_LIGHT_HPP

#include "engine/components/sky.hpp"

#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace vlx::engine
{
    struct ProbeLighting
    {
        math::Vec3 sunDirection{0.0f, 1.0f, 0.0f};
        math::Vec3 sunIlluminance{0.0f};
        math::Vec3 skyBrightness{0.0f};
        components::Sky sky;
        float bounceStrength{1.0f};
        float glowStrength{1.0f};

        bool isSimilar(const ProbeLighting& other) const;
    };

    struct ProbeLight
    {
        static constexpr uint32_t k_side = 20;
        static constexpr uint32_t k_wordCount = k_side * k_side;
        static constexpr uint32_t k_softLightWords = 64;

        using Words = std::span<const uint32_t, k_wordCount>;

        ProbeLighting lighting;
        std::array<uint32_t, k_wordCount> words{};

        bool isClose(Words other) const;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_LIGHT_HPP
