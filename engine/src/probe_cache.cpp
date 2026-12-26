#include "probe_cache.hpp"

#include <algorithm>
#include <functional>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr size_t k_removedShare = 16;
        constexpr uint32_t k_cellBits = 20;
        constexpr uint64_t k_cellMask = (uint64_t(1) << k_cellBits) - 1;

        uint64_t getBytes(const ProbeCache::Pictures& pictures)
        {
            return sizeof(pictures) + pictures.words.size() * sizeof(uint32_t);
        }
    } //namespace

    size_t ProbeCache::CellHash::operator()(const ProbeCell& cell) const
    {
        uint64_t key = cell.grid;

        for(int axis = 0; axis < 3; ++axis)
            key = (key << k_cellBits) | (static_cast<uint32_t>(cell.cell[axis]) & k_cellMask);

        return std::hash<uint64_t>{}(key);
    }

    void ProbeCache::setLimit(uint64_t bytes)
    {
        m_limit = bytes;

        if(m_limit == 0)
            clear();

        makeRoom();
    }

    void ProbeCache::clear()
    {
        m_entries = {};
        m_indices.clear();
        m_memoryBytes = 0;
    }

    void ProbeCache::store(const ProbeCell& cell, const math::Vec3& position, double lookTime, std::span<const uint32_t> words)
    {
        if(m_limit == 0)
            return;

        const auto [found, isNew] = m_indices.try_emplace(cell, static_cast<uint32_t>(m_entries.size()));

        if(isNew)
            m_entries.push_back({cell, position});
        else
            m_memoryBytes -= getBytes(m_entries[found->second]);

        Pictures& pictures = m_entries[found->second];
        pictures.lookTime = lookTime;
        pictures.useTime = lookTime;
        pictures.words.assign(words.begin(), words.end());

        m_memoryBytes += getBytes(pictures);
        makeRoom();
    }

    const ProbeCache::Pictures* ProbeCache::use(const ProbeCell& cell, double time)
    {
        const auto found = m_indices.find(cell);

        if(found == m_indices.end())
            return nullptr;

        Pictures& pictures = m_entries[found->second];
        pictures.useTime = time;
        return &pictures;
    }

    bool ProbeCache::contains(const ProbeCell& cell) const
    {
        return m_indices.contains(cell);
    }

    void ProbeCache::forget(const math::AABB& area)
    {
        removeIf([&area](const Pictures& pictures) { return math::contains(area, pictures.position); });
    }

    uint32_t ProbeCache::getCount() const
    {
        return static_cast<uint32_t>(m_entries.size());
    }

    uint64_t ProbeCache::getMemoryBytes() const
    {
        return m_memoryBytes;
    }

    void ProbeCache::makeRoom()
    {
        while(m_memoryBytes > m_limit && !m_entries.empty())
        {
            m_useTimes.clear();

            for(const Pictures& pictures : m_entries)
                m_useTimes.push_back(pictures.useTime);

            const auto newestRemoved = m_useTimes.begin() + m_useTimes.size() / k_removedShare;
            std::nth_element(m_useTimes.begin(), newestRemoved, m_useTimes.end());

            const double limit = *newestRemoved;
            removeIf([limit](const Pictures& pictures) { return pictures.useTime <= limit; });
        }
    }

    template<typename Predicate>
    void ProbeCache::removeIf(Predicate&& predicate)
    {
        for(size_t i = 0; i < m_entries.size();)
        {
            if(!predicate(m_entries[i]))
            {
                ++i;
                continue;
            }

            m_memoryBytes -= getBytes(m_entries[i]);
            m_indices.erase(m_entries[i].cell);

            if(i + 1 < m_entries.size())
            {
                m_entries[i] = std::move(m_entries.back());
                m_indices[m_entries[i].cell] = static_cast<uint32_t>(i);
            }

            m_entries.pop_back();
        }
    }
} //namespace vlx::engine
