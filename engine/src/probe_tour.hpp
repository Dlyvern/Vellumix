#ifndef VLX_ENGINE_PROBE_TOUR_HPP
#define VLX_ENGINE_PROBE_TOUR_HPP

#include "probe_cache.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <span>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    class ProbeTour
    {
    public:
        struct Area
        {
            math::IVec3 count{0};
            float spacing{1.0f};
        };

        void start(std::span<const ProbeCell> cells, std::vector<Area> areas, const math::Vec3& viewer);
        void stop();
        bool goOn();

        bool isActive() const;
        const math::Vec3& getStop() const;
        std::vector<ProbeCell> takeCells();

        uint32_t getCellCount() const;
        uint32_t getOpenCount() const;

    private:
        using Cells = std::unordered_set<ProbeCell, ProbeCellHash>;

        static math::IVec3 getMargin(const Area& area);
        bool isInside(const ProbeCell& cell, const math::Vec3& stop) const;
        void addStops(uint32_t grid, const math::Vec3& viewer);

        std::vector<Area> m_areas;
        Cells m_open;
        std::vector<math::Vec3> m_stops;
        math::Vec3 m_stop{0.0f};
        uint32_t m_cellCount{0};
        bool m_active{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_TOUR_HPP
