#ifndef VLX_ENGINE_PROBE_BLOCK_HPP
#define VLX_ENGINE_PROBE_BLOCK_HPP

#include "engine/detail_level.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <bitset>
#include <cstddef>
#include <cstdint>

namespace vlx::engine
{
    struct ProbeKind
    {
        float spacing{0.0f};
        uint32_t detail{0};
        DetailLevel modelDetail{DetailLevel::Normal};

        bool operator==(const ProbeKind&) const = default;
    };

    struct ProbeCell
    {
        uint32_t grid{0};
        math::IVec3 cell{0};

        static float getSpacing(uint32_t grid, float fineSpacing);
        bool isInside(const math::AABB& area, float fineSpacing) const;

        bool operator==(const ProbeCell&) const = default;
    };

    struct ProbeCellHash
    {
        size_t operator()(const ProbeCell& cell) const;
    };

    struct ProbeBlock
    {
        static constexpr int32_t k_side = 8;
        static constexpr uint32_t k_placeCount = k_side * k_side * k_side;

        uint32_t grid{0};
        math::IVec3 block{0};

        static ProbeBlock of(const ProbeCell& cell);
        static uint32_t getIndex(const ProbeCell& cell);

        ProbeCell getCell(uint32_t index) const;
        math::AABB getBounds(float fineSpacing) const;
        float getDistance(const math::Vec3& position, float fineSpacing) const;

        bool operator==(const ProbeBlock&) const = default;
    };

    struct ProbeBlockHash
    {
        size_t operator()(const ProbeBlock& block) const;
    };

    struct ProbeWish
    {
        ProbeBlock block;
        float distance{0.0f};
    };

    using ProbePlaces = std::bitset<ProbeBlock::k_placeCount>;
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_BLOCK_HPP
