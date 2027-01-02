#include "world_gaps.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace vlx::engine
{
    WorldGaps::WorldGaps(std::vector<math::AABB> areas) : m_areas(std::move(areas))
    {

    }

    WorldGaps WorldGaps::find(const PresentCells& present, const ArrivedCells& arrived, const math::AABB& area, float viewDistance, const std::function<bool(const CellPlace&)>& isFarVersionShown)
    {
        constexpr float k_farVersionReach = 32.0f;
        constexpr float k_anyHeight = std::numeric_limits<float>::max();

        std::vector<math::AABB> areas;

        for(const auto& [place, cell] : present.getAll())
        {
            if(arrived.contains(place))
                continue;

            const math::Vec2 corner = place.getCorner();
            const math::AABB bounds = cell.bounds.value_or(math::AABB{{corner.x, -k_anyHeight, corner.y}, {corner.x + CellPlace::k_size, k_anyHeight, corner.y + CellPlace::k_size}});

            if(!math::intersects(math::AABB{bounds.min - viewDistance, bounds.max + viewDistance}, area))
                continue;

            const float reach = isFarVersionShown(place) ? k_farVersionReach : viewDistance;
            areas.push_back({bounds.min - reach, bounds.max + reach});
        }

        return WorldGaps(std::move(areas));
    }

    bool WorldGaps::contains(const math::Vec3& position) const
    {
        return std::ranges::any_of(m_areas, [&](const math::AABB& area) { return math::contains(area, position); });
    }

    std::span<const math::AABB> WorldGaps::getAreas() const
    {
        return m_areas;
    }

    bool WorldGaps::operator==(const WorldGaps& other) const
    {
        return std::ranges::equal(m_areas, other.m_areas, [](const math::AABB& a, const math::AABB& b) { return a.min == b.min && a.max == b.max; });
    }
} //namespace vlx::engine
