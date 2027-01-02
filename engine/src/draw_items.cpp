#include "draw_items.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

namespace vlx::engine
{
    SectionLevel DrawItem::chooseLevel(float scale, float allowedError) const
    {
        SectionLevel chosen{firstIndex, indexCount, 0.0f, groups};

        for(const SectionLevel& level : getLevels())
        {
            if(level.error * errorScale * scale > allowedError)
                break;

            chosen = level;
        }

        return chosen;
    }

    const GeometryBuffer* DrawBatch::findGeometry() const
    {
        return itemCount > 0 ? geometry : nullptr;
    }

    DrawBatch DrawItems::makeBatch(const DrawItem& item)
    {
        return {item.geometry, item.isMasked(), item.isMirrored(), item.isDoubleSided(), item.getIndexType(), item.hasSubsurface(), item.sways(), item.isGround(), item.program};
    }

    uint32_t DrawItems::roundToGroups(uint32_t itemCount)
    {
        return (itemCount + k_itemsPerGroup - 1) / k_itemsPerGroup * k_itemsPerGroup;
    }

    void DrawItems::rebuild(std::span<const DrawItem> items)
    {
        m_order.clear();

        for(uint32_t i = 0; i < items.size(); ++i)
        {
            if(items[i].geometry)
                m_order.push_back(i);
        }

        std::sort(m_order.begin(), m_order.end(), [items](uint32_t a, uint32_t b)
        {
            const ProgramId& programA = items[a].program;
            const ProgramId& programB = items[b].program;

            return std::tie(programA.index, programA.generation, items[a].sortKey, items[a].firstIndex, a) < std::tie(programB.index, programB.generation, items[b].sortKey, items[b].firstIndex, b);
        });

        m_batches.clear();
        m_rooms.clear();
        m_items.clear();
        m_levels.clear();
        m_ownBounds.clear();
        m_instances.clear();
        m_sections.clear();
        m_lastSection = {};
        m_places.assign(items.size(), {});
        m_changes.firstNewLevel = 0;
        m_changes.firstNewBounds = 0;
        m_changes.slots.clear();

        for(const uint32_t index : m_order)
        {
            const DrawBatch batch = makeBatch(items[index]);

            if(m_batches.empty() || !m_batches.back().drawsLike(batch))
            {
                const uint32_t firstItem = roundToGroups(static_cast<uint32_t>(m_items.size()));

                m_items.resize(firstItem);
                m_instances.resize(firstItem);
                m_batches.push_back(batch);
                m_batches.back().firstItem = firstItem;
                m_rooms.emplace_back();
            }

            m_items.emplace_back();
            m_instances.emplace_back();
            m_places[index] = {static_cast<uint32_t>(m_batches.size() - 1), m_rooms.back().used++};
            write(items[index], m_places[index]);
        }

        m_items.resize(roundToGroups(static_cast<uint32_t>(m_items.size())));
        m_instances.resize(m_items.size());
        m_neededLevels = m_levels.size();

        for(Room& room : m_rooms)
            room.size = roundToGroups(room.used);

        makeGroups();
    }

    void DrawItems::add(std::span<const DrawItem> items, std::span<const uint32_t> added)
    {
        m_places.resize(std::max(m_places.size(), items.size()));

        for(const uint32_t index : added)
        {
            m_places[index].batch = findBatch(items[index]);
            ++m_rooms[m_places[index].batch].wanted;
        }

        if(std::ranges::any_of(m_rooms, [](const Room& room) { return room.wanted > room.getFreeCount(); }))
            makeRoom();

        for(const uint32_t index : added)
        {
            Place& place = m_places[index];
            Room& room = m_rooms[place.batch];

            if(room.free.empty())
            {
                place.slot = room.used++;
            }
            else
            {
                place.slot = room.free.back();
                room.free.pop_back();
            }

            write(items[index], place);
            m_changes.slots.push_back(m_batches[place.batch].firstItem + place.slot);
        }

        for(Room& room : m_rooms)
            room.wanted = 0;
    }

    void DrawItems::remove(std::span<const DrawItem> items, uint32_t removed)
    {
        const Place place = m_places[removed];
        DrawBatch& batch = m_batches[place.batch];
        const uint32_t slot = batch.firstItem + place.slot;

        m_items[slot] = {};
        m_instances[slot] = {};
        m_rooms[place.batch].free.push_back(place.slot);
        m_changes.slots.push_back(slot);

        batch.triangleGroupCount -= items[removed].groups.count;
        --batch.itemCount;
    }

    bool DrawItems::isWasteful() const
    {
        constexpr size_t k_smallTable = 1024;
        constexpr size_t k_fewLevels = 64 * 1024;

        size_t needed = 0;

        for(const DrawBatch& batch : m_batches)
            needed += roundToGroups(batch.itemCount);

        return m_items.size() > k_smallTable + 2 * needed || m_levels.size() > k_fewLevels + 2 * m_neededLevels;
    }

    uint32_t DrawItems::getSlot(uint32_t item) const
    {
        const Place& place = m_places[item];
        return m_batches[place.batch].firstItem + place.slot;
    }

    uint32_t DrawItems::findBatch(const DrawItem& item)
    {
        const DrawBatch wanted = makeBatch(item);
        const auto found = std::ranges::find_if(m_batches, [&wanted](const DrawBatch& batch) { return batch.drawsLike(wanted); });

        if(found == m_batches.end())
        {
            m_batches.push_back(wanted);
            m_rooms.emplace_back();
            return static_cast<uint32_t>(m_batches.size() - 1);
        }

        return static_cast<uint32_t>(found - m_batches.begin());
    }

    DrawItems::SectionPlace DrawItems::findSection(const DrawItem& item)
    {
        const SectionKey section{item.mesh, item.section};

        if(section == m_lastSection)
            return m_lastPlace;

        const auto [found, isNew] = m_sections.try_emplace(section);

        if(isNew)
        {
            found->second.firstLevel = static_cast<uint32_t>(m_levels.size());
            m_levels.push_back({item.firstIndex, item.indexCount, 0.0f, item.groups});

            for(const SectionLevel& level : item.getLevels())
                m_levels.push_back({level.firstIndex, level.indexCount, level.error * item.errorScale, level.groups});

            if(item.ownBounds)
            {
                found->second.ownBounds = static_cast<uint32_t>(m_ownBounds.size());
                m_ownBounds.push_back(*item.ownBounds);
            }
        }

        m_lastSection = section;
        m_lastPlace = found->second;
        return m_lastPlace;
    }

    void DrawItems::makeRoom()
    {
        std::vector<Item> items;
        std::vector<InstanceGpuData> instances;

        for(size_t i = 0; i < m_batches.size(); ++i)
        {
            Room& room = m_rooms[i];
            const size_t first = m_batches[i].firstItem;

            if(room.wanted > room.getFreeCount())
            {
                const uint32_t needed = m_batches[i].itemCount + room.wanted;
                room.size = roundToGroups(needed + std::max(needed / 4, k_itemsPerGroup));
            }

            m_batches[i].firstItem = static_cast<uint32_t>(items.size());

            items.insert(items.end(), m_items.begin() + first, m_items.begin() + first + room.used);
            instances.insert(instances.end(), m_instances.begin() + first, m_instances.begin() + first + room.used);
            items.resize(m_batches[i].firstItem + room.size);
            instances.resize(items.size());
        }

        m_items = std::move(items);
        m_instances = std::move(instances);
        makeGroups();
    }

    void DrawItems::makeGroups()
    {
        m_groups.clear();

        for(uint32_t batch = 0; batch < m_batches.size(); ++batch)
        {
            const uint32_t firstGroup = m_batches[batch].firstItem / k_itemsPerGroup;
            const uint32_t lastGroup = firstGroup + m_rooms[batch].size / k_itemsPerGroup - 1;

            for(uint32_t group = firstGroup; group <= lastGroup; ++group)
                m_groups.push_back({firstGroup, batch, group == lastGroup ? 1u : 0u});
        }

        m_changes.everything = true;
    }

    void DrawItems::write(const DrawItem& item, const Place& place)
    {
        constexpr uint32_t k_startsObject = 1;
        constexpr uint32_t k_translucent = 2;
        constexpr uint32_t k_doubleSided = 4;
        constexpr uint32_t k_sways = 8;

        DrawBatch& batch = m_batches[place.batch];
        const uint32_t slot = batch.firstItem + place.slot;
        const uint32_t flags = (item.section == 0 ? k_startsObject : 0) | (item.isTranslucent() ? k_translucent : 0) | (item.isDoubleSided() ? k_doubleSided : 0) | (item.sways() ? k_sways : 0);

        const SectionPlace section = findSection(item);

        m_items[slot] = {item.firstVertex, flags, section.firstLevel, item.levelCount + 1, section.ownBounds};
        m_instances[slot] = {item.objectIndex, item.materialIndex};
        batch.triangleGroupCount += item.groups.count;
        ++batch.itemCount;
    }

    std::span<const DrawBatch> DrawItems::getBatches() const
    {
        return m_batches;
    }

    std::span<const DrawItems::Item> DrawItems::getItems() const
    {
        return m_items;
    }

    std::span<const DrawItems::Level> DrawItems::getLevels() const
    {
        return m_levels;
    }

    std::span<const math::AABB> DrawItems::getOwnBounds() const
    {
        return m_ownBounds;
    }

    std::span<const InstanceGpuData> DrawItems::getInstances() const
    {
        return m_instances;
    }

    std::span<const DrawItems::Group> DrawItems::getGroups() const
    {
        return m_groups;
    }

    const DrawItems::Changes& DrawItems::getChanges() const
    {
        return m_changes;
    }

    void DrawItems::forgetChanges()
    {
        m_changes.everything = false;
        m_changes.firstNewLevel = m_levels.size();
        m_changes.firstNewBounds = m_ownBounds.size();
        m_changes.slots.clear();
    }
} //namespace vlx::engine
