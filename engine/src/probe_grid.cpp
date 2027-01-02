#include "probe_grid.hpp"

#include "probe_placement.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::engine
{
    namespace
    {
        constexpr float k_followDistance = 0.75f;
        constexpr double k_fadeSeconds = 0.3;
        constexpr double k_settleSeconds = 2.0;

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

    void ProbeGrid::follow(const math::Vec3& position, bool exactly)
    {
        if(m_slots.empty())
            return;

        const float freeDistance = exactly ? 0.0f : k_followDistance;
        const math::Vec3 cell = position / m_spacing;
        const math::IVec3 lastCenter = m_center;

        for(int axis = 0; axis < 3; ++axis)
        {
            if(!m_placed || std::abs(cell[axis] - static_cast<float>(m_center[axis])) > freeDistance)
                m_center[axis] = static_cast<int32_t>(std::lround(cell[axis]));
        }

        if(m_placed && m_center == lastCenter)
            return;

        const bool jumps = !m_placed || exactly || glm::any(glm::greaterThanEqual(glm::abs(m_center - lastCenter) * 2, m_count));

        m_firstCell = m_center - m_count / 2;
        assignCells(!jumps);
        m_placed = true;
    }

    void ProbeGrid::assignCells(bool fadeIn)
    {
        for(int32_t z = 0; z < m_count.z; ++z)
        {
            for(int32_t y = 0; y < m_count.y; ++y)
            {
                for(int32_t x = 0; x < m_count.x; ++x)
                {
                    const math::IVec3 cell = m_firstCell + math::IVec3(x, y, z);
                    Slot& slot = m_slots[getIndex(cell)];

                    if(m_placed && slot.cell == cell)
                        continue;

                    slot = {};
                    slot.cell = cell;
                    slot.offset = ProbePlacement::getFirstOffset(m_spacing);
                    slot.nextOffset = slot.offset;
                    slot.fadesIn = fadeIn;
                }
            }
        }
    }

    uint32_t ProbeGrid::getIndex(const math::IVec3& cell) const
    {
        return static_cast<uint32_t>(wrap(cell.x, m_count.x) + m_count.x * (wrap(cell.y, m_count.y) + m_count.y * wrap(cell.z, m_count.z)));
    }

    void ProbeGrid::markLooked(uint32_t slot, double time)
    {
        Slot& data = m_slots[slot];
        data.offset = data.nextOffset;
        data.lookTime = time;
        data.hasNewPictures = true;
        data.hasChanged = false;
        data.isIncomplete = false;
    }

    void ProbeGrid::markRestored(uint32_t slot, const math::Vec3& position, double time)
    {
        m_slots[slot].nextOffset = position - math::Vec3(m_slots[slot].cell) * m_spacing;
        markLooked(slot, time);
        markPlaced(slot);
    }

    void ProbeGrid::markLit(uint32_t slot, double time)
    {
        Slot& data = m_slots[slot];
        data.relightTime = time;
        data.hasNewPictures = false;
        data.hasSavedLight = true;
        markReady(data, time);
    }

    void ProbeGrid::markReady(Slot& slot, double time)
    {
        slot.readyTime = slot.fadesIn ? time : time - k_fadeSeconds;
    }

    void ProbeGrid::markPlaced(uint32_t slot)
    {
        m_slots[slot].needsPlaceCheck = false;
        m_slots[slot].isPlaced = true;
    }

    void ProbeGrid::markIncomplete(uint32_t slot)
    {
        m_slots[slot].isIncomplete = true;
    }

    void ProbeGrid::finishIncomplete(const WorldGaps& gaps)
    {
        for(uint32_t i = 0; i < getSlotCount(); ++i)
        {
            if(m_slots[i].isIncomplete && !gaps.contains(getPosition(i)))
                lookAgain(m_slots[i]);
        }
    }

    void ProbeGrid::lookAgain(Slot& slot)
    {
        slot.hasChanged = true;
        slot.needsPlaceCheck = true;
        slot.moves = 0;
    }

    bool ProbeGrid::move(uint32_t slot, const math::Vec3& offset)
    {
        Slot& data = m_slots[slot];

        if(data.moves == ProbePlacement::k_maxMoves)
            return false;

        ++data.moves;
        data.nextOffset = offset;
        return true;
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
                    lookAgain(m_slots[getIndex({x, y, z})]);
            }
        }
    }

    float ProbeGrid::relight(uint32_t slot, double time, float reactionSpeed)
    {
        Slot& data = m_slots[slot];
        const double seconds = time - data.relightTime;
        const bool startsNew = data.readyTime == k_never || !data.isPlaced;

        data.relightTime = time;
        data.hasNewPictures = false;
        data.hasSavedLight = false;

        if(data.readyTime == k_never)
            markReady(data, time);

        return startsNew ? 1.0f : static_cast<float>(1.0 - std::exp(-seconds * reactionSpeed));
    }

    bool ProbeGrid::hasLooked(uint32_t slot) const
    {
        return m_slots[slot].lookTime != k_never;
    }

    bool ProbeGrid::hasChanged(uint32_t slot) const
    {
        return m_slots[slot].hasChanged;
    }

    bool ProbeGrid::hasToMove(uint32_t slot) const
    {
        return m_slots[slot].nextOffset != m_slots[slot].offset;
    }

    bool ProbeGrid::needsPlaceCheck(uint32_t slot) const
    {
        return m_slots[slot].needsPlaceCheck;
    }

    bool ProbeGrid::needsRelight(uint32_t slot) const
    {
        return m_slots[slot].hasNewPictures;
    }

    bool ProbeGrid::isReady(uint32_t slot) const
    {
        return m_slots[slot].readyTime != k_never && m_slots[slot].isPlaced;
    }

    bool ProbeGrid::isIncomplete(uint32_t slot) const
    {
        return m_slots[slot].isIncomplete;
    }

    bool ProbeGrid::hasSavedLight(uint32_t slot) const
    {
        return m_slots[slot].hasSavedLight;
    }

    bool ProbeGrid::hasSettled(uint32_t slot, double time) const
    {
        return isReady(slot) && !hasSavedLight(slot) && time - m_slots[slot].readyTime >= k_settleSeconds;
    }

    double ProbeGrid::getLookTime(uint32_t slot) const
    {
        return m_slots[slot].lookTime;
    }

    double ProbeGrid::getRelightTime(uint32_t slot) const
    {
        return m_slots[slot].relightTime;
    }

    std::optional<uint32_t> ProbeGrid::findSlot(const math::IVec3& cell) const
    {
        if(!m_placed)
            return std::nullopt;

        const uint32_t slot = getIndex(cell);
        return m_slots[slot].cell == cell ? std::optional(slot) : std::nullopt;
    }

    const math::IVec3& ProbeGrid::getCell(uint32_t slot) const
    {
        return m_slots[slot].cell;
    }

    const math::Vec3& ProbeGrid::getOffset(uint32_t slot) const
    {
        return m_slots[slot].offset;
    }

    math::Vec3 ProbeGrid::getPosition(uint32_t slot) const
    {
        return math::Vec3(m_slots[slot].cell) * m_spacing + m_slots[slot].offset;
    }

    math::Vec3 ProbeGrid::getLookPosition(uint32_t slot) const
    {
        return math::Vec3(m_slots[slot].cell) * m_spacing + m_slots[slot].nextOffset;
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

    math::AABB ProbeGrid::getBounds() const
    {
        return {(math::Vec3(m_firstCell) - 0.5f) * m_spacing, (math::Vec3(m_firstCell + m_count) - 0.5f) * m_spacing};
    }

    uint32_t ProbeGrid::getLookedCount() const
    {
        return static_cast<uint32_t>(std::count_if(m_slots.begin(), m_slots.end(), [](const Slot& slot) { return slot.lookTime != k_never; }));
    }

    uint32_t ProbeGrid::getReadyCount() const
    {
        return static_cast<uint32_t>(std::count_if(m_slots.begin(), m_slots.end(), [](const Slot& slot) { return slot.readyTime != k_never && slot.isPlaced; }));
    }
} //namespace vlx::engine
