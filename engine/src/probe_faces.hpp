#ifndef VLX_ENGINE_PROBE_FACES_HPP
#define VLX_ENGINE_PROBE_FACES_HPP

#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>

namespace vlx::engine
{
    struct ProbeFace
    {
        math::Vec3 forward;
        math::Vec3 up;
    };

    inline constexpr uint32_t k_probeFacesX = 3;
    inline constexpr uint32_t k_probeFacesY = 2;

    inline const std::array<ProbeFace, k_probeFacesX * k_probeFacesY> k_probeFaces
    {
        ProbeFace{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}}, ProbeFace{{-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
        ProbeFace{{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}, ProbeFace{{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        ProbeFace{{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}}, ProbeFace{{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}}
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_FACES_HPP
