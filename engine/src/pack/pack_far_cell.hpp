#ifndef VLX_ENGINE_PACK_PACK_FAR_CELL_HPP
#define VLX_ENGINE_PACK_PACK_FAR_CELL_HPP

#include "engine/cell_place.hpp"

#include "vellumix/math/aabb.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace vlx::engine
{
    struct PackFarCell
    {
        CellPlace place;
        math::AABB bounds;

        static std::vector<std::byte> write(std::span<const PackFarCell> cells);
        static std::vector<PackFarCell> read(std::span<const std::byte> bytes);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PACK_PACK_FAR_CELL_HPP
