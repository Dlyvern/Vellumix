#ifndef VLX_ENGINE_RECEIVER_MAP_HPP
#define VLX_ENGINE_RECEIVER_MAP_HPP

#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>

namespace vlx::engine
{
    struct ReceiverMap
    {
        std::array<math::Vec4, 3> toTiles{};
        uint64_t tiles{0};
        uint32_t tilesPerSide{0};
        uint32_t padding{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_RECEIVER_MAP_HPP
