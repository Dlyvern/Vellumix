#include "probe_tour.hpp"

#include <algorithm>
#include <utility>

namespace vlx::engine
{
    void ProbeTour::start(std::span<const ProbeCell> cells, std::vector<Area> areas, const math::Vec3& viewer)
    {
        stop();

        m_areas = std::move(areas);
        m_open.insert(cells.begin(), cells.end());
        m_cellCount = static_cast<uint32_t>(m_open.size());
        m_stop = viewer;
        m_active = true;

        for(uint32_t grid = 0; grid < m_areas.size(); ++grid)
            addStops(grid, viewer);
    }

    void ProbeTour::stop()
    {
        m_active = false;
        m_open = {};
        m_stops = {};
        m_cellCount = 0;
    }

    void ProbeTour::addStops(uint32_t grid, const math::Vec3& viewer)
    {
        const Area& area = m_areas[grid];
        const math::IVec3 block = area.count - getMargin(area) * 2;
        const math::IVec3 anchor = math::IVec3(glm::round(viewer / area.spacing)) - block / 2;
        const size_t earlierStops = m_stops.size();

        Cells blocks;

        for(const ProbeCell& cell : m_open)
        {
            if(cell.grid != grid || std::any_of(m_stops.begin(), m_stops.begin() + earlierStops, [&](const math::Vec3& stop) { return isInside(cell, stop); }))
                continue;

            const ProbeCell index{grid, math::IVec3(glm::floor(math::Vec3(cell.cell - anchor) / math::Vec3(block)))};

            if(blocks.insert(index).second)
                m_stops.push_back(math::Vec3(anchor + index.cell * block + block / 2) * area.spacing);
        }
    }

    math::IVec3 ProbeTour::getMargin(const Area& area)
    {
        constexpr int32_t k_margin = 3;

        return glm::min((area.count - 1) / 4, math::IVec3(k_margin));
    }

    bool ProbeTour::isInside(const ProbeCell& cell, const math::Vec3& stop) const
    {
        const Area& area = m_areas[cell.grid];
        const math::IVec3 margin = getMargin(area);
        const math::IVec3 first = math::IVec3(glm::round(stop / area.spacing)) - area.count / 2;
        const math::IVec3 place = cell.cell - first;

        return glm::all(glm::greaterThanEqual(place, margin)) && glm::all(glm::lessThan(place, area.count - margin));
    }

    bool ProbeTour::goOn()
    {
        while(m_active && !m_stops.empty())
        {
            const auto next = std::ranges::min_element(m_stops, {}, [this](const math::Vec3& stop) { return math::length(stop - m_stop); });
            const math::Vec3 stop = *next;

            *next = m_stops.back();
            m_stops.pop_back();

            if(std::ranges::none_of(m_open, [&](const ProbeCell& cell) { return isInside(cell, stop); }))
                continue;

            m_stop = stop;
            return true;
        }

        return false;
    }

    bool ProbeTour::isActive() const
    {
        return m_active;
    }

    const math::Vec3& ProbeTour::getStop() const
    {
        return m_stop;
    }

    std::vector<ProbeCell> ProbeTour::takeCells()
    {
        std::vector<ProbeCell> cells;

        for(auto cell = m_open.begin(); cell != m_open.end();)
        {
            if(!isInside(*cell, m_stop))
            {
                ++cell;
                continue;
            }

            cells.push_back(*cell);
            cell = m_open.erase(cell);
        }

        return cells;
    }

    uint32_t ProbeTour::getCellCount() const
    {
        return m_cellCount;
    }

    uint32_t ProbeTour::getOpenCount() const
    {
        return static_cast<uint32_t>(m_open.size());
    }
} //namespace vlx::engine
