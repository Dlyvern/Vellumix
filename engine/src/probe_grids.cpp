#include "probe_grids.hpp"

#include <algorithm>

namespace vlx::engine
{
    namespace
    {
        constexpr float k_coarseScale = 4.0f;
        constexpr double k_lookedPriority = 1e12;
        constexpr double k_newPicturesPriority = -1e12;
        constexpr double k_changedWeight = 16.0;
        constexpr double k_firstLookWeights[ProbeGrids::k_maxGrids]{1.0, 0.25};
        constexpr double k_ageWeights[ProbeGrids::k_maxGrids]{1.0, 1.0 / 3.0};
    } //namespace

    void ProbeGrids::clear()
    {
        m_grids.assign(1, {});
    }

    void ProbeGrids::reset(const math::IVec3& count, float spacing, bool coarseGrid)
    {
        m_grids.assign(coarseGrid ? 2 : 1, {});

        for(ProbeGrid& grid : m_grids)
        {
            grid.reset(count, spacing);
            spacing *= k_coarseScale;
        }
    }

    void ProbeGrids::follow(const math::Vec3& position)
    {
        for(ProbeGrid& grid : m_grids)
            grid.follow(position);
    }

    void ProbeGrids::choosePictures(uint32_t lookCount, uint32_t restoreCount, const math::Vec3& position, double time, double freshTime, const ProbeCache& cache,
        std::vector<uint32_t>& looks, std::vector<uint32_t>& restores)
    {
        m_candidates.clear();
        m_cached.clear();

        uint32_t probe = 0;

        for(uint32_t i = 0; i < m_grids.size(); ++i)
        {
            const ProbeGrid& grid = m_grids[i];

            for(uint32_t slot = 0; slot < grid.getSlotCount(); ++slot, ++probe)
            {
                if(grid.hasLooked(slot))
                {
                    if(grid.getLookTime(slot) >= freshTime)
                        continue;

                    const double age = (time - grid.getLookTime(slot)) * k_ageWeights[i];
                    m_candidates.push_back({k_lookedPriority - (grid.hasChanged(slot) ? age * k_changedWeight : age), probe});
                    continue;
                }

                const math::Vec3 cells = (grid.getPosition(slot) - position) / grid.getSpacing();
                const Candidate candidate{math::dot(cells, cells) * k_firstLookWeights[i], probe};

                if(restoreCount > 0 && cache.contains({i, grid.getCell(slot)}))
                    m_cached.push_back(candidate);
                else
                    m_candidates.push_back(candidate);
            }
        }

        looks.clear();
        restores.clear();

        takeBest(lookCount, m_candidates, looks);
        takeBest(restoreCount, m_cached, restores);
    }

    void ProbeGrids::chooseRelights(uint32_t count, double time, std::vector<uint32_t>& probes)
    {
        m_candidates.clear();

        uint32_t probe = 0;

        for(uint32_t i = 0; i < m_grids.size(); ++i)
        {
            const ProbeGrid& grid = m_grids[i];

            for(uint32_t slot = 0; slot < grid.getSlotCount(); ++slot, ++probe)
            {
                if(!grid.hasLooked(slot))
                    continue;

                const double urgency = grid.needsRelight(slot) ? k_newPicturesPriority : 0.0;
                m_candidates.push_back({(grid.getRelightTime(slot) - time) * k_ageWeights[i] + urgency, probe});
            }
        }

        probes.clear();
        takeBest(count, m_candidates, probes);
    }

    void ProbeGrids::takeBest(uint32_t count, std::vector<Candidate>& candidates, std::vector<uint32_t>& probes)
    {
        const auto middle = candidates.begin() + std::min<size_t>(count, candidates.size());

        std::partial_sort(candidates.begin(), middle, candidates.end(), [](const Candidate& a, const Candidate& b)
        {
            return a.priority != b.priority ? a.priority < b.priority : a.probe < b.probe;
        });

        for(auto candidate = candidates.begin(); candidate != middle; ++candidate)
            probes.push_back(candidate->probe);
    }

    ProbeGrids::Place ProbeGrids::find(uint32_t probe) const
    {
        const uint32_t slots = m_grids.front().getSlotCount();
        return {probe / slots, probe % slots};
    }

    void ProbeGrids::markLooked(uint32_t probe, double time)
    {
        const Place place = find(probe);
        m_grids[place.grid].markLooked(place.slot, time);
    }

    void ProbeGrids::markChanged(const math::AABB& area)
    {
        for(ProbeGrid& grid : m_grids)
            grid.markChanged(area);
    }

    float ProbeGrids::relight(uint32_t probe, double time, float reactionSpeed)
    {
        const Place place = find(probe);
        return m_grids[place.grid].relight(place.slot, time, reactionSpeed);
    }

    ProbeCell ProbeGrids::getCell(uint32_t probe) const
    {
        const Place place = find(probe);
        return {place.grid, m_grids[place.grid].getCell(place.slot)};
    }

    math::Vec3 ProbeGrids::getPosition(uint32_t probe) const
    {
        const Place place = find(probe);
        return m_grids[place.grid].getPosition(place.slot);
    }

    float ProbeGrids::getSpacing(uint32_t probe) const
    {
        return m_grids[find(probe).grid].getSpacing();
    }

    float ProbeGrids::getFade(uint32_t probe, double time) const
    {
        const Place place = find(probe);
        return m_grids[place.grid].getFade(place.slot, time);
    }

    std::span<const ProbeGrid> ProbeGrids::getGrids() const
    {
        return m_grids;
    }

    const ProbeGrid& ProbeGrids::getWidest() const
    {
        return m_grids.back();
    }

    uint32_t ProbeGrids::getProbeCount() const
    {
        return m_grids.front().getSlotCount() * static_cast<uint32_t>(m_grids.size());
    }

    uint32_t ProbeGrids::getReadyCount() const
    {
        uint32_t ready = 0;

        for(const ProbeGrid& grid : m_grids)
            ready += grid.getReadyCount();

        return ready;
    }
} //namespace vlx::engine
