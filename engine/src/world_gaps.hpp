#ifndef VLX_ENGINE_WORLD_GAPS_HPP
#define VLX_ENGINE_WORLD_GAPS_HPP

#include "arrived_cells.hpp"

#include "engine/cell_place.hpp"
#include "engine/present_cells.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <functional>
#include <span>
#include <vector>

namespace vlx::engine
{
    class WorldGaps
    {
    public:
        WorldGaps() = default;
        explicit WorldGaps(std::vector<math::AABB> areas);

        static WorldGaps find(const PresentCells& present, const ArrivedCells& arrived, const math::AABB& area, float viewDistance, const std::function<bool(const CellPlace&)>& isFarVersionShown);

        bool contains(const math::Vec3& position) const;
        std::span<const math::AABB> getAreas() const;

        bool operator==(const WorldGaps& other) const;

    private:
        std::vector<math::AABB> m_areas;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WORLD_GAPS_HPP
