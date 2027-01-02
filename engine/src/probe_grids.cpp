#include "probe_grids.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>

namespace vlx::engine
{
    namespace
    {
        constexpr double k_lookedPriority = 1e12;
        constexpr double k_newPicturesPriority = -1e12;
        constexpr double k_changedWeight = 16.0;
        constexpr double k_firstLookWeights[ProbeGrids::k_maxGrids]{1.0, 0.25};
        constexpr double k_ageWeights[ProbeGrids::k_maxGrids]{1.0, 1.0 / 3.0};
    } //namespace

    void ProbeGrids::clear()
    {
        m_grids.assign(1, {});
        m_neededBlocks.clear();
        m_waitsForFiles = false;
    }

    void ProbeGrids::reset(const math::IVec3& count, float spacing, bool coarseGrid)
    {
        m_grids.assign(coarseGrid ? 2 : 1, {});

        for(uint32_t i = 0; i < m_grids.size(); ++i)
            m_grids[i].reset(count, ProbeCell::getSpacing(i, spacing));
    }

    void ProbeGrids::setSceneBounds(const std::optional<math::AABB>& bounds)
    {
        m_sceneBounds = bounds;
    }

    void ProbeGrids::follow(const math::Vec3& viewer, bool exactly)
    {
        for(size_t i = 0; i < m_grids.size(); ++i)
        {
            const bool isWide = i > 0;
            m_grids[i].follow(isWide && m_sceneBounds ? moveToScene(m_grids[i], viewer, *m_sceneBounds) : viewer, exactly);
        }
    }

    void ProbeGrids::goTo(const math::Vec3& middle)
    {
        for(ProbeGrid& grid : m_grids)
            grid.follow(middle, true);
    }

    math::Vec3 ProbeGrids::moveToScene(const ProbeGrid& grid, const math::Vec3& viewer, const math::AABB& scene)
    {
        const int32_t cellsBelow = grid.getCount().y / 2;
        const int32_t cellsAbove = grid.getCount().y - 1 - cellsBelow;

        const float spacing = grid.getSpacing();
        const auto below = static_cast<float>(cellsBelow);
        const auto above = static_cast<float>(cellsAbove);

        const float onGround = std::floor(scene.min.y / spacing) + below;
        const float underTop = std::ceil(scene.max.y / spacing) - above;
        const float height = viewer.y / spacing;

        const float inScene = std::clamp(height, std::min(onGround, underTop), std::max(onGround, underTop));
        const float aroundViewer = std::clamp(inScene, height - above, height + below);

        return {viewer.x, aroundViewer * spacing, viewer.z};
    }

    void ProbeGrids::choosePictures(uint32_t lookCount, uint32_t restoreCount, const math::Vec3& position, double time, double freshTime, const ProbeCache& cache, const ProbeIndex* saved,
        std::vector<uint32_t>& looks, std::vector<uint32_t>& restores)
    {
        m_candidates.clear();
        m_cached.clear();
        m_neededBlocks.clear();
        m_waitsForFiles = false;

        std::optional<ProbeBlock> block;
        ProbePlaces inMemory;
        ProbePlaces onDisk;
        uint32_t probe = 0;

        for(uint32_t i = 0; i < m_grids.size(); ++i)
        {
            const ProbeGrid& grid = m_grids[i];

            for(uint32_t slot = 0; slot < grid.getSlotCount(); ++slot, ++probe)
            {
                const bool hasToMove = grid.hasToMove(slot);

                if(grid.hasLooked(slot) && !hasToMove)
                {
                    if(grid.getLookTime(slot) >= freshTime && !grid.hasChanged(slot))
                        continue;

                    const double age = (time - grid.getLookTime(slot)) * k_ageWeights[i];
                    m_candidates.push_back({k_lookedPriority - (grid.hasChanged(slot) ? age * k_changedWeight : age), probe});
                    continue;
                }

                const math::Vec3 cells = (grid.getPosition(slot) - position) / grid.getSpacing();
                const Candidate candidate{math::dot(cells, cells) * k_firstLookWeights[i], probe};

                if(hasToMove)
                {
                    m_candidates.push_back(candidate);
                    continue;
                }

                const ProbeCell cell{i, grid.getCell(slot)};
                const uint32_t place = ProbeBlock::getIndex(cell);

                if(block != ProbeBlock::of(cell))
                {
                    block = ProbeBlock::of(cell);
                    inMemory = cache.getPhotos(*block);

                    const ProbeIndex::Block* content = saved ? saved->find(*block) : nullptr;
                    onDisk = content ? content->photos : ProbePlaces();
                }

                if(inMemory[place] || onDisk[place])
                    m_neededBlocks.insert(*block);

                if(inMemory[place] && restoreCount > 0)
                    m_cached.push_back(candidate);
                else if(inMemory[place] || !onDisk[place])
                    m_candidates.push_back(candidate);
                else
                    m_waitsForFiles = true;
            }
        }

        looks.clear();
        restores.clear();

        takeBest(lookCount, m_candidates, looks);
        takeBest(restoreCount, m_cached, restores);
    }

    void ProbeGrids::chooseRelights(uint32_t count, double time, bool keepSavedLight, std::vector<uint32_t>& probes)
    {
        m_candidates.clear();

        uint32_t probe = 0;

        for(uint32_t i = 0; i < m_grids.size(); ++i)
        {
            const ProbeGrid& grid = m_grids[i];

            for(uint32_t slot = 0; slot < grid.getSlotCount(); ++slot, ++probe)
            {
                if(!grid.hasLooked(slot) || (keepSavedLight && grid.hasSavedLight(slot)))
                    continue;

                const double urgency = grid.needsRelight(slot) ? k_newPicturesPriority : 0.0;
                m_candidates.push_back({(grid.getRelightTime(slot) - time) * k_ageWeights[i] + urgency, probe});
            }
        }

        probes.clear();
        takeBest(count, m_candidates, probes);
    }

    void ProbeGrids::addWishes(const math::Vec3& position, std::vector<ProbeWish>& wishes) const
    {
        for(const ProbeBlock& block : m_neededBlocks)
            wishes.push_back({block, block.getDistance(position, m_grids.front().getSpacing())});
    }

    void ProbeGrids::addWishesAhead(const math::Vec3& position, const ProbeIndex& saved, std::vector<ProbeWish>& wishes) const
    {
        for(uint32_t i = 0; i < m_grids.size(); ++i)
        {
            const math::IVec3 low = ProbeBlock::of({i, m_grids[i].getFirstCell()}).block - 1;
            const math::IVec3 high = ProbeBlock::of({i, m_grids[i].getFirstCell() + m_grids[i].getCount() - 1}).block + 1;

            for(int32_t z = low.z; z <= high.z; ++z)
            {
                for(int32_t y = low.y; y <= high.y; ++y)
                {
                    for(int32_t x = low.x; x <= high.x; ++x)
                    {
                        const ProbeBlock block{i, {x, y, z}};

                        if(saved.find(block) && !m_neededBlocks.contains(block))
                            wishes.push_back({block, block.getDistance(position, m_grids.front().getSpacing())});
                    }
                }
            }
        }
    }

    bool ProbeGrids::isWaitingForFiles() const
    {
        return m_waitsForFiles;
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

    void ProbeGrids::markRestored(uint32_t probe, const math::Vec3& position, double time)
    {
        const Place place = find(probe);
        m_grids[place.grid].markRestored(place.slot, position, time);
    }

    void ProbeGrids::markLit(uint32_t probe, double time)
    {
        const Place place = find(probe);
        m_grids[place.grid].markLit(place.slot, time);
    }

    void ProbeGrids::markChanged(const math::AABB& area)
    {
        for(ProbeGrid& grid : m_grids)
            grid.markChanged(area);
    }

    void ProbeGrids::markPlaced(uint32_t probe)
    {
        const Place place = find(probe);
        m_grids[place.grid].markPlaced(place.slot);
    }

    void ProbeGrids::markIncomplete(uint32_t probe)
    {
        const Place place = find(probe);
        m_grids[place.grid].markIncomplete(place.slot);
    }

    void ProbeGrids::finishIncomplete(const WorldGaps& gaps)
    {
        for(ProbeGrid& grid : m_grids)
            grid.finishIncomplete(gaps);
    }

    bool ProbeGrids::move(uint32_t probe, const math::Vec3& offset)
    {
        const Place place = find(probe);
        return m_grids[place.grid].move(place.slot, offset);
    }

    float ProbeGrids::relight(uint32_t probe, double time, float reactionSpeed)
    {
        const Place place = find(probe);
        return m_grids[place.grid].relight(place.slot, time, reactionSpeed);
    }

    std::optional<uint32_t> ProbeGrids::find(const ProbeCell& cell) const
    {
        if(cell.grid >= m_grids.size())
            return std::nullopt;

        const std::optional<uint32_t> slot = m_grids[cell.grid].findSlot(cell.cell);
        return slot ? std::optional(cell.grid * m_grids.front().getSlotCount() + *slot) : std::nullopt;
    }

    bool ProbeGrids::hasToMove(uint32_t probe) const
    {
        const Place place = find(probe);
        return m_grids[place.grid].hasToMove(place.slot);
    }

    bool ProbeGrids::needsPlaceCheck(uint32_t probe) const
    {
        const Place place = find(probe);
        return m_grids[place.grid].needsPlaceCheck(place.slot);
    }

    bool ProbeGrids::isReady(uint32_t probe) const
    {
        const Place place = find(probe);
        return m_grids[place.grid].isReady(place.slot);
    }

    bool ProbeGrids::isIncomplete(uint32_t probe) const
    {
        const Place place = find(probe);
        return m_grids[place.grid].isIncomplete(place.slot);
    }

    bool ProbeGrids::hasSettled(uint32_t probe, double time) const
    {
        const Place place = find(probe);
        return m_grids[place.grid].hasSettled(place.slot, time);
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

    math::Vec3 ProbeGrids::getLookPosition(uint32_t probe) const
    {
        const Place place = find(probe);
        return m_grids[place.grid].getLookPosition(place.slot);
    }

    float ProbeGrids::getSpacing(uint32_t probe) const
    {
        return m_grids[find(probe).grid].getSpacing();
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

    uint32_t ProbeGrids::getLookedCount() const
    {
        uint32_t looked = 0;

        for(const ProbeGrid& grid : m_grids)
            looked += grid.getLookedCount();

        return looked;
    }

    uint32_t ProbeGrids::getReadyCount() const
    {
        uint32_t ready = 0;

        for(const ProbeGrid& grid : m_grids)
            ready += grid.getReadyCount();

        return ready;
    }
} //namespace vlx::engine
