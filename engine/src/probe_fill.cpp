#include "probe_fill.hpp"

#include "probe_photo.hpp"
#include "probe_placement.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <utility>

namespace vlx::engine
{
    void ProbeFill::start(const math::Vec3& viewer, std::vector<float> spacings, uint32_t detail, const SceneLook& scene, double time)
    {
        stop();

        m_viewer = viewer;
        m_spacings = std::move(spacings);
        m_directions = ProbePhoto::makeDirections(detail);
        m_reachInCells = static_cast<float>(detail) * 0.5f;
        m_lastMissing = std::numeric_limits<size_t>::max();
        m_useTime = time;
        m_active = true;

        addStarts(scene);
    }

    void ProbeFill::stop()
    {
        m_active = false;
        m_surfaces = {};
        m_wanted = {};
        m_waiting = {};
        m_returned = {};
        m_unloaded = {};
        m_unloadedCount = 0;
        m_starts = {};
    }

    bool ProbeFill::isActive() const
    {
        return m_active;
    }

    double ProbeFill::makeUseTime()
    {
        constexpr double k_step = 0.000001;

        m_useTime -= k_step;
        return m_useTime;
    }

    double ProbeFill::getUseTime() const
    {
        return m_useTime;
    }

    void ProbeFill::addStarts(const SceneLook& scene)
    {
        constexpr int32_t k_reach = 64;
        constexpr int32_t k_side = 2 * k_reach + 1;
        constexpr size_t k_maxStarts = 65536;

        const auto widest = static_cast<uint32_t>(m_spacings.size() - 1);
        const math::Vec3 viewer = m_viewer / m_spacings.back();
        const math::IVec3 first = math::IVec3(glm::round(viewer)) - k_reach;
        std::vector<bool> touched(static_cast<size_t>(k_side) * k_side * k_side);

        for(const SceneLook::Object& object : scene.getObjects())
        {
            const math::IVec3 low(glm::clamp(glm::floor(object.bounds.min / m_spacings.back()) - math::Vec3(first), math::Vec3(0.0f), math::Vec3(k_side)));
            const math::IVec3 high(glm::clamp(glm::floor(object.bounds.max / m_spacings.back()) + 1.0f - math::Vec3(first), math::Vec3(-1.0f), math::Vec3(k_side - 1)));

            for(int32_t z = low.z; z <= high.z; ++z)
                for(int32_t y = low.y; y <= high.y; ++y)
                    for(int32_t x = low.x; x <= high.x; ++x)
                        touched[(static_cast<size_t>(z) * k_side + y) * k_side + x] = true;
        }

        std::vector<Candidate> starts;

        for(size_t i = 0; i < touched.size(); ++i)
        {
            if(!touched[i])
                continue;

            const auto index = static_cast<int32_t>(i);
            const math::IVec3 cell = first + math::IVec3(index % k_side, index / k_side % k_side, index / k_side / k_side);
            starts.push_back({math::length(math::Vec3(cell) - viewer), {widest, cell}});
        }

        std::ranges::sort(starts, isFarther);

        if(starts.size() > k_maxStarts)
            starts.erase(starts.begin(), starts.end() - k_maxStarts);

        for(const Candidate& start : starts)
            m_starts.push_back(start.cell);

        for(uint32_t grid = 0; grid < m_spacings.size(); ++grid)
            m_starts.push_back({grid, math::IVec3(glm::round(m_viewer / m_spacings[grid]))});
    }

    bool ProbeFill::isFarther(const Candidate& a, const Candidate& b)
    {
        return a.distance > b.distance;
    }

    void ProbeFill::take(size_t count, ProbeCache& cache, const ProbeIndex* saved, std::vector<Place>& places)
    {
        constexpr size_t k_maxKnownPerFrame = 256;

        places.clear();

        for(size_t known = exploreLoaded(k_maxKnownPerFrame, cache, saved); places.size() < count && known < k_maxKnownPerFrame;)
        {
            const std::optional<Place> place = takeNext();

            if(!place)
                return;

            if(const ProbeCache::Pictures* pictures = isWanted(place->cell) ? cache.use(place->cell, makeUseTime()) : cache.find(place->cell))
            {
                explore(pictures->position, *pictures->words);
                ++known;
                continue;
            }

            if(saved && saved->contains(place->cell))
            {
                m_unloaded[ProbeBlock::of(place->cell)].push_back(place->cell);
                ++m_unloadedCount;
                continue;
            }

            places.push_back(*place);
        }
    }

    size_t ProbeFill::exploreLoaded(size_t count, const ProbeCache& cache, const ProbeIndex* saved)
    {
        size_t explored = 0;

        for(auto entry = m_unloaded.begin(); entry != m_unloaded.end() && explored < count;)
        {
            auto& [block, cells] = *entry;
            const ProbePlaces loaded = cache.getPhotos(block);

            m_unloadedCount -= std::erase_if(cells, [&](const ProbeCell& cell)
            {
                if(loaded[ProbeBlock::getIndex(cell)] && explored < count)
                {
                    const ProbeCache::Pictures* pictures = cache.find(cell);
                    explore(pictures->position, *pictures->words);
                    ++explored;
                    return true;
                }

                if(loaded[ProbeBlock::getIndex(cell)] || (saved && saved->contains(cell)))
                    return false;

                m_returned.push_back(makePlace(cell));
                return true;
            });

            entry = cells.empty() ? m_unloaded.erase(entry) : std::next(entry);
        }

        return explored;
    }

    void ProbeFill::addWishes(std::vector<ProbeWish>& wishes) const
    {
        for(const auto& [block, cells] : m_unloaded)
            wishes.push_back({block, block.getDistance(m_viewer, m_spacings.front())});
    }

    std::optional<ProbeFill::Place> ProbeFill::takeNext()
    {
        if(!m_returned.empty())
        {
            const Place place = m_returned.back();
            m_returned.pop_back();
            return place;
        }

        if(!m_waiting.empty())
        {
            std::ranges::pop_heap(m_waiting, isFarther);
            const ProbeCell cell = m_waiting.back().cell;
            m_waiting.pop_back();
            return makePlace(cell);
        }

        while(!m_starts.empty())
        {
            const ProbeCell cell = m_starts.back();
            m_starts.pop_back();

            if(!m_wanted.contains(cell))
                return makePlace(cell);
        }

        return std::nullopt;
    }

    ProbeFill::Place ProbeFill::makePlace(const ProbeCell& cell) const
    {
        const float spacing = m_spacings[cell.grid];
        return {cell, math::Vec3(cell.cell) * spacing + ProbePlacement::getFirstOffset(spacing)};
    }

    void ProbeFill::giveBack(std::span<const Place> places)
    {
        if(m_active)
            m_returned.insert(m_returned.end(), places.begin(), places.end());
    }

    void ProbeFill::explore(const math::Vec3& position, std::span<const uint32_t> pictures)
    {
        constexpr float k_shaderBias = 0.4f;

        if(!m_active)
            return;

        const ProbePhoto photo(pictures, m_directions.size());

        for(uint32_t grid = 0; grid < m_spacings.size(); ++grid)
        {
            const math::Vec3 start = position / m_spacings[grid];
            std::optional<math::IVec3> last;

            for(size_t texel = 0; texel < m_directions.size(); ++texel)
            {
                const float distance = photo.getDistance(texel) / m_spacings[grid];

                if(distance <= 0.0f || distance > m_reachInCells)
                    continue;

                const math::Vec3 surface = start + m_directions[texel] * distance;
                const math::IVec3 low(glm::floor(surface - k_shaderBias));
                const math::IVec3 high(glm::floor(surface + k_shaderBias));
                const math::IVec3 both = low + high;

                if(last == both)
                    continue;

                last = both;

                if(!m_surfaces.insert({grid, both}).second)
                    continue;

                for(int32_t z = low.z; z <= high.z + 1; ++z)
                    for(int32_t y = low.y; y <= high.y + 1; ++y)
                        for(int32_t x = low.x; x <= high.x + 1; ++x)
                            add({grid, {x, y, z}});
            }
        }
    }

    void ProbeFill::add(const ProbeCell& cell)
    {
        if(m_wanted.insert(cell).second)
            wait(cell);
    }

    void ProbeFill::wait(const ProbeCell& cell)
    {
        m_waiting.push_back({math::length(math::Vec3(cell.cell) - m_viewer / m_spacings[cell.grid]), cell});
        std::ranges::push_heap(m_waiting, isFarther);
    }

    bool ProbeFill::startAgain(const ProbeCache& cache, const ProbeIndex* saved)
    {
        for(const ProbeCell& cell : m_wanted)
        {
            if(!cache.contains(cell) && !(saved && saved->contains(cell)))
                wait(cell);
        }

        const bool isBetter = m_waiting.size() < m_lastMissing;
        m_lastMissing = m_waiting.size();

        return isBetter && !m_waiting.empty();
    }

    bool ProbeFill::isWanted(const ProbeCell& cell) const
    {
        return m_wanted.contains(cell);
    }

    bool ProbeFill::hasWork() const
    {
        return !m_returned.empty() || !m_waiting.empty() || !m_unloaded.empty() || !m_starts.empty();
    }

    uint32_t ProbeFill::getFoundCount() const
    {
        return static_cast<uint32_t>(m_wanted.size());
    }

    uint32_t ProbeFill::getWaitingCount() const
    {
        return static_cast<uint32_t>(m_waiting.size() + m_returned.size() + m_unloadedCount);
    }

    uint32_t ProbeFill::getUncheckedCount() const
    {
        return static_cast<uint32_t>(m_starts.size());
    }

    std::vector<ProbeCell> ProbeFill::findFilled(const ProbeCache& cache, const ProbeIndex* saved) const
    {
        std::vector<ProbeCell> cells;
        std::ranges::copy_if(m_wanted, std::back_inserter(cells), [&](const ProbeCell& cell) { return cache.contains(cell) || (saved && saved->contains(cell)); });
        return cells;
    }
} //namespace vlx::engine
