#include "probe_grid.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::engine
{
    namespace
    {
        constexpr float k_followDistance = 0.75f;
        constexpr double k_fadeSeconds = 0.3;

        int32_t wrap(int32_t value, int32_t count)
        {
            const int32_t remainder = value % count;
            return remainder < 0 ? remainder + count : remainder;
        }
    } //namespace

    void ProbeGrid::reset(const math::IVec3& count, float spacing)
    {
        m_count = count;
        m_spacing = spacing;
        m_placed = false;
        m_slots.assign(static_cast<size_t>(count.x) * count.y * count.z, {});
    }

    void ProbeGrid::follow(const math::Vec3& position)
    {
        if(m_slots.empty())
            return;

        const math::Vec3 cell = position / m_spacing;
        bool moved = !m_placed;

        for(int axis = 0; axis < 3; ++axis)
        {
            if(m_placed && std::abs(cell[axis] - static_cast<float>(m_center[axis])) <= k_followDistance)
                continue;

            m_center[axis] = static_cast<int32_t>(std::lround(cell[axis]));
            moved = true;
        }

        if(!moved)
            return;

        m_firstCell = m_center - m_count / 2;
        assignCells();
        m_placed = true;
    }

    void ProbeGrid::assignCells()
    {
        for(int32_t z = 0; z < m_count.z; ++z)
        {
            for(int32_t y = 0; y < m_count.y; ++y)
            {
                for(int32_t x = 0; x < m_count.x; ++x)
                {
                    const math::IVec3 cell = m_firstCell + math::IVec3(x, y, z);
                    Slot& slot = getSlot(cell);

                    if(!m_placed || slot.cell != cell)
                        slot = {cell};
                }
            }
        }
    }

    ProbeGrid::Slot& ProbeGrid::getSlot(const math::IVec3& cell)
    {
        return m_slots[wrap(cell.x, m_count.x) + m_count.x * (wrap(cell.y, m_count.y) + m_count.y * wrap(cell.z, m_count.z))];
    }

    void ProbeGrid::markLooked(uint32_t slot, double time)
    {
        Slot& data = m_slots[slot];
        data.lookTime = time;
        data.hasNewPictures = true;
        data.hasChanged = false;
    }

    void ProbeGrid::markChanged(const math::AABB& area)
    {
        if(!m_placed)
            return;

        const math::Vec3 first(m_firstCell);
        const math::Vec3 last(m_firstCell + m_count - 1);

        math::IVec3 low;
        math::IVec3 high;

        for(int axis = 0; axis < 3; ++axis)
        {
            low[axis] = static_cast<int32_t>(std::clamp(std::ceil(area.min[axis] / m_spacing), first[axis], last[axis] + 1.0f));
            high[axis] = static_cast<int32_t>(std::clamp(std::floor(area.max[axis] / m_spacing), first[axis] - 1.0f, last[axis]));
        }

        for(int32_t z = low.z; z <= high.z; ++z)
        {
            for(int32_t y = low.y; y <= high.y; ++y)
            {
                for(int32_t x = low.x; x <= high.x; ++x)
                    getSlot({x, y, z}).hasChanged = true;
            }
        }
    }

    float ProbeGrid::relight(uint32_t slot, double time, float reactionSpeed)
    {
        Slot& data = m_slots[slot];
        const bool first = data.readyTime == k_never;
        const double seconds = time - data.relightTime;

        data.relightTime = time;
        data.hasNewPictures = false;

        if(!first)
            return static_cast<float>(1.0 - std::exp(-seconds * reactionSpeed));

        data.readyTime = time;
        return 1.0f;
    }

    bool ProbeGrid::hasLooked(uint32_t slot) const
    {
        return m_slots[slot].lookTime != k_never;
    }

    bool ProbeGrid::hasChanged(uint32_t slot) const
    {
        return m_slots[slot].hasChanged;
    }

    bool ProbeGrid::needsRelight(uint32_t slot) const
    {
        return m_slots[slot].hasNewPictures;
    }

    double ProbeGrid::getLookTime(uint32_t slot) const
    {
        return m_slots[slot].lookTime;
    }

    double ProbeGrid::getRelightTime(uint32_t slot) const
    {
        return m_slots[slot].relightTime;
    }

    const math::IVec3& ProbeGrid::getCell(uint32_t slot) const
    {
        return m_slots[slot].cell;
    }

    math::Vec3 ProbeGrid::getPosition(uint32_t slot) const
    {
        return math::Vec3(m_slots[slot].cell) * m_spacing;
    }

    float ProbeGrid::getFade(uint32_t slot, double time) const
    {
        const double readyTime = m_slots[slot].readyTime;

        if(readyTime == k_never)
            return 0.0f;

        return static_cast<float>(std::clamp((time - readyTime) / k_fadeSeconds, 0.0, 1.0));
    }

    const math::IVec3& ProbeGrid::getFirstCell() const
    {
        return m_firstCell;
    }

    const math::IVec3& ProbeGrid::getCount() const
    {
        return m_count;
    }

    float ProbeGrid::getSpacing() const
    {
        return m_spacing;
    }

    uint32_t ProbeGrid::getSlotCount() const
    {
        return static_cast<uint32_t>(m_slots.size());
    }

    uint32_t ProbeGrid::getReadyCount() const
    {
        return static_cast<uint32_t>(std::count_if(m_slots.begin(), m_slots.end(), [](const Slot& slot) { return slot.readyTime != k_never; }));
    }
} //namespace vlx::engine
