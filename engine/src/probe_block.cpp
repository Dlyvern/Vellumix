#include "probe_block.hpp"

#include <functional>

namespace vlx::engine
{
    namespace
    {
        size_t makeHash(uint32_t grid, const math::IVec3& place)
        {
            constexpr uint32_t k_axisBits = 20;
            constexpr uint64_t k_axisMask = (uint64_t(1) << k_axisBits) - 1;

            uint64_t key = grid;

            for(int axis = 0; axis < 3; ++axis)
                key = (key << k_axisBits) | (static_cast<uint32_t>(place[axis]) & k_axisMask);

            return std::hash<uint64_t>{}(key);
        }
    } //namespace

    float ProbeCell::getSpacing(uint32_t grid, float fineSpacing)
    {
        constexpr float k_coarseScale = 4.0f;

        return grid == 0 ? fineSpacing : fineSpacing * k_coarseScale;
    }

    bool ProbeCell::isInside(const math::AABB& area, float fineSpacing) const
    {
        const float spacing = getSpacing(grid, fineSpacing);
        const math::Vec3 position = math::Vec3(cell) * spacing;
        const math::Vec3 reach(spacing * 0.5f);

        return math::contains({area.min - reach, area.max + reach}, position);
    }

    size_t ProbeCellHash::operator()(const ProbeCell& cell) const
    {
        return makeHash(cell.grid, cell.cell);
    }

    ProbeBlock ProbeBlock::of(const ProbeCell& cell)
    {
        return {cell.grid, (cell.cell - (cell.cell & (k_side - 1))) / k_side};
    }

    uint32_t ProbeBlock::getIndex(const ProbeCell& cell)
    {
        const math::IVec3 place = cell.cell & (k_side - 1);
        return static_cast<uint32_t>(place.x + k_side * (place.y + k_side * place.z));
    }

    ProbeCell ProbeBlock::getCell(uint32_t index) const
    {
        const auto place = static_cast<int32_t>(index);
        return {grid, block * k_side + math::IVec3(place % k_side, place / k_side % k_side, place / (k_side * k_side))};
    }

    math::AABB ProbeBlock::getBounds(float fineSpacing) const
    {
        const float spacing = ProbeCell::getSpacing(grid, fineSpacing);
        const math::Vec3 first = (math::Vec3(block * k_side) - 0.5f) * spacing;

        return {first, first + spacing * static_cast<float>(k_side)};
    }

    float ProbeBlock::getDistance(const math::Vec3& position, float fineSpacing) const
    {
        const math::AABB bounds = getBounds(fineSpacing);
        return math::length(position - glm::clamp(position, bounds.min, bounds.max));
    }

    size_t ProbeBlockHash::operator()(const ProbeBlock& block) const
    {
        return makeHash(block.grid, block.block);
    }
} //namespace vlx::engine
