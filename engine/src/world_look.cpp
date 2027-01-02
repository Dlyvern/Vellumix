#include "world_look.hpp"

#include <span>
#include <utility>

namespace vlx::engine
{
    std::vector<math::AABB> WorldLook::Compared::findDifferences()
    {
        return SceneLook(std::move(before)).findDifferences(SceneLook(std::move(now)));
    }

    WorldLook::WorldLook(SceneLook always, Cells cells) : m_always(std::move(always)), m_cells(std::move(cells))
    {

    }

    void WorldLook::setCell(const CellPlace& place, std::optional<SceneLook> look)
    {
        m_cells.insert_or_assign(place, std::move(look));
    }

    void WorldLook::update(const WorldLook& now)
    {
        m_always = now.m_always;
        std::erase_if(m_cells, [&now](const auto& cell) { return !now.m_cells.contains(cell.first); });

        for(const auto& [place, look] : now.m_cells)
        {
            if(look)
                setCell(place, look);
        }
    }

    std::vector<math::AABB> WorldLook::findDifferences(const WorldLook& now) const
    {
        Compared compared;
        add(compared.before, m_always);
        add(compared.now, now.m_always);
        addCells(now.m_cells, compared);

        for(const auto& [place, look] : m_cells)
        {
            if(look && !now.m_cells.contains(place))
                add(compared.before, *look);
        }

        return compared.findDifferences();
    }

    std::vector<math::AABB> WorldLook::findCellDifferences(const Cells& now) const
    {
        Compared compared;
        addCells(now, compared);
        return compared.findDifferences();
    }

    const SceneLook& WorldLook::getAlways() const
    {
        return m_always;
    }

    const WorldLook::Cells& WorldLook::getCells() const
    {
        return m_cells;
    }

    SceneLook WorldLook::flatten() const
    {
        std::vector<SceneLook::Object> objects;
        add(objects, m_always);

        for(const auto& [place, look] : m_cells)
        {
            if(look)
                add(objects, *look);
        }

        return SceneLook(std::move(objects));
    }

    void WorldLook::add(std::vector<SceneLook::Object>& objects, const SceneLook& look)
    {
        const std::span<const SceneLook::Object> added = look.getObjects();
        objects.insert(objects.end(), added.begin(), added.end());
    }

    void WorldLook::addCells(const Cells& now, Compared& compared) const
    {
        for(const auto& [place, look] : now)
        {
            const auto known = m_cells.find(place);
            const bool wasNeverSeen = known != m_cells.end() && !known->second;

            if(!look || wasNeverSeen)
                continue;

            add(compared.now, *look);

            if(known != m_cells.end())
                add(compared.before, *known->second);
        }
    }
} //namespace vlx::engine
