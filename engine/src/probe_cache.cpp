#include "probe_cache.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        bool isSamePlace(const math::Vec3& a, const math::Vec3& b)
        {
            constexpr float k_rounding = 0.001f;

            return math::length(a - b) <= k_rounding;
        }
    } //namespace

    uint64_t ProbeCache::Changes::getBytes() const
    {
        uint64_t bytes = 0;

        for(const Pictures& pictures : places)
            bytes += ProbeCache::getBytes(pictures);

        return bytes;
    }

    bool ProbeCache::Block::isNew() const
    {
        return newPhotos.any() || newLights.any();
    }

    uint64_t ProbeCache::getBytes(size_t wordCount)
    {
        return sizeof(Pictures) + wordCount * sizeof(uint32_t) + sizeof(ProbeLight);
    }

    uint64_t ProbeCache::getBytes(const Pictures& pictures)
    {
        return (pictures.words ? pictures.words->size() * sizeof(uint32_t) : 0) + (pictures.light ? sizeof(ProbeLight) : 0);
    }

    void ProbeCache::setLimit(uint64_t bytes)
    {
        m_limit = bytes;

        if(m_limit == 0)
            clear();

        makeRoom(0, std::numeric_limits<double>::max(), true);
    }

    void ProbeCache::clear()
    {
        m_blocks.clear();
        m_photoCount = 0;
        m_memoryBytes = 0;
    }

    ProbeCache::Block& ProbeCache::getBlock(const ProbeBlock& block)
    {
        const auto [found, isAdded] = m_blocks.try_emplace(block);

        if(isAdded)
        {
            found->second.places.resize(ProbeBlock::k_placeCount);
            found->second.bytes = k_emptyBlockBytes;
            m_memoryBytes += found->second.bytes;
        }

        return found->second;
    }

    ProbeCache::Pictures ProbeCache::change(Block& block, uint32_t index, Pictures pictures)
    {
        const uint64_t before = getBytes(block.places[index]);
        const uint64_t after = getBytes(pictures);

        m_photoCount -= block.photos[index] ? 1 : 0;
        m_photoCount += pictures.words ? 1 : 0;
        m_memoryBytes = m_memoryBytes - before + after;

        block.bytes = block.bytes - before + after;
        block.photos.set(index, pictures.words != nullptr);
        return std::exchange(block.places[index], std::move(pictures));
    }

    void ProbeCache::remove(Blocks::iterator block)
    {
        m_photoCount -= static_cast<uint32_t>(block->second.photos.count());
        m_memoryBytes -= block->second.bytes;
        m_blocks.erase(block);
    }

    void ProbeCache::add(const ProbeBlock& block, std::vector<Pictures> places, double time)
    {
        if(m_limit == 0 || places.empty())
            return;

        Block& data = getBlock(block);
        data.useTime = std::max(data.useTime, time);

        for(Pictures& added : places)
        {
            const uint32_t index = ProbeBlock::getIndex(added.cell);
            const Pictures& known = data.places[index];

            if(data.photos[index])
                continue;

            if(known.light && isSamePlace(known.position, added.position))
                added.light = known.light;
            else
                data.newLights.reset(index);

            added.lookTime = time;
            change(data, index, std::move(added));
        }
    }

    void ProbeCache::store(const ProbeCell& cell, const math::Vec3& position, double lookTime, double useTime, std::span<const uint32_t> words)
    {
        if(m_limit == 0)
            return;

        Block& block = getBlock(ProbeBlock::of(cell));
        const uint32_t index = ProbeBlock::getIndex(cell);
        const bool isMoved = !isSamePlace(block.places[index].position, position);

        block.useTime = std::max(block.useTime, useTime);

        if(block.photos[index] && !isMoved && std::ranges::equal(*block.places[index].words, words))
        {
            block.places[index].lookTime = lookTime;
            return;
        }

        Pictures pictures{cell, position, lookTime, std::make_shared<const std::vector<uint32_t>>(words.begin(), words.end())};

        if(isMoved)
            block.newLights.reset(index);
        else
            pictures.light = block.places[index].light;

        change(block, index, std::move(pictures));
        block.newPhotos.set(index);
        block.changeTime = std::max(block.changeTime, lookTime);

        makeRoom(0, std::numeric_limits<double>::max(), true);
    }

    void ProbeCache::storeLight(const ProbeCell& cell, const math::Vec3& position, const ProbeLight& light, double time, bool isPhotoSaved)
    {
        const Pictures* known = find(cell);

        if(m_limit == 0 || (known ? !isSamePlace(known->position, position) : !isPhotoSaved))
            return;

        Block& block = getBlock(ProbeBlock::of(cell));
        const uint32_t index = ProbeBlock::getIndex(cell);
        const std::shared_ptr<const ProbeLight>& stored = block.places[index].light;

        if(stored && stored->lighting.isSimilar(light.lighting) && stored->isClose(light.words))
            return;

        Pictures pictures = block.places[index];
        pictures.cell = cell;
        pictures.position = position;
        pictures.light = std::make_shared<const ProbeLight>(light);

        change(block, index, std::move(pictures));
        block.newLights.set(index);
        block.changeTime = std::max(block.changeTime, time);
        block.useTime = std::max(block.useTime, time);
    }

    std::vector<ProbeCache::Pictures> ProbeCache::forget(const math::AABB& area, float fineSpacing)
    {
        std::vector<Pictures> forgotten;

        for(auto entry = m_blocks.begin(); entry != m_blocks.end();)
        {
            const auto current = entry++;
            Block& block = current->second;

            if(!math::intersects(current->first.getBounds(fineSpacing), area))
                continue;

            for(uint32_t i = 0; i < ProbeBlock::k_placeCount; ++i)
            {
                if(!current->first.getCell(i).isInside(area, fineSpacing))
                    continue;

                if(Pictures pictures = change(block, i, {}); pictures.words || pictures.light)
                    forgotten.push_back(std::move(pictures));

                block.newPhotos.reset(i);
                block.newLights.reset(i);
            }

            if(block.photos.none() && !block.isNew())
                remove(current);
        }

        return forgotten;
    }

    bool ProbeCache::makeRoom(uint64_t bytes, double usedBefore, bool losesNew)
    {
        while(m_memoryBytes + bytes > m_limit)
        {
            auto oldest = m_blocks.end();

            for(auto entry = m_blocks.begin(); entry != m_blocks.end(); ++entry)
            {
                const Block& block = entry->second;

                if(block.useTime >= usedBefore || block.writes > 0 || (block.isNew() && !losesNew))
                    continue;

                if(oldest == m_blocks.end() || std::pair(block.isNew(), block.useTime) < std::pair(oldest->second.isNew(), oldest->second.useTime))
                    oldest = entry;
            }

            if(oldest == m_blocks.end())
                return false;

            remove(oldest);
        }

        return true;
    }

    const ProbeCache::Pictures* ProbeCache::use(const ProbeCell& cell, double time)
    {
        const Pictures* pictures = find(cell);

        if(pictures)
            use(ProbeBlock::of(cell), time);

        return pictures;
    }

    void ProbeCache::use(const ProbeBlock& block, double time)
    {
        const auto found = m_blocks.find(block);

        if(found != m_blocks.end())
            found->second.useTime = std::max(found->second.useTime, time);
    }

    const ProbeCache::Pictures* ProbeCache::find(const ProbeCell& cell) const
    {
        const auto found = m_blocks.find(ProbeBlock::of(cell));

        if(found == m_blocks.end())
            return nullptr;

        const uint32_t index = ProbeBlock::getIndex(cell);
        return found->second.photos[index] ? &found->second.places[index] : nullptr;
    }

    bool ProbeCache::contains(const ProbeCell& cell) const
    {
        return find(cell) != nullptr;
    }

    ProbePlaces ProbeCache::getPhotos(const ProbeBlock& block) const
    {
        const auto found = m_blocks.find(block);
        return found != m_blocks.end() ? found->second.photos : ProbePlaces();
    }

    std::vector<ProbeBlock> ProbeCache::findChanged(double changedBefore) const
    {
        std::vector<ProbeBlock> changed;

        for(const auto& [block, data] : m_blocks)
        {
            if(data.isNew() && data.changeTime <= changedBefore)
                changed.push_back(block);
        }

        return changed;
    }

    ProbeCache::Changes ProbeCache::startWriting(const ProbeBlock& block, const ProbeLighting& lighting)
    {
        Changes changes{block};
        const auto found = m_blocks.find(block);

        if(found == m_blocks.end())
            return changes;

        Block& data = found->second;

        for(uint32_t i = 0; i < ProbeBlock::k_placeCount; ++i)
        {
            const Pictures& pictures = data.places[i];

            if(data.newLights[i] && !pictures.light->lighting.isSimilar(lighting))
                data.newLights.reset(i);

            if(data.newPhotos[i] || data.newLights[i])
                changes.places.push_back({pictures.cell, pictures.position, pictures.lookTime, data.newPhotos[i] ? pictures.words : nullptr, data.newLights[i] ? pictures.light : nullptr});
        }

        data.writes += changes.places.empty() ? 0 : 1;
        return changes;
    }

    void ProbeCache::finishWriting(const Changes& changes, bool isSaved)
    {
        const auto found = m_blocks.find(changes.block);

        if(found == m_blocks.end())
            return;

        Block& data = found->second;
        data.writes -= std::min(data.writes, 1u);

        if(!isSaved)
            return;

        for(const Pictures& written : changes.places)
        {
            const uint32_t index = ProbeBlock::getIndex(written.cell);
            const Pictures& pictures = data.places[index];

            if(written.words && written.words == pictures.words)
                data.newPhotos.reset(index);

            if(written.light && written.light == pictures.light)
                data.newLights.reset(index);
        }
    }

    uint32_t ProbeCache::getCount() const
    {
        return m_photoCount;
    }

    uint64_t ProbeCache::getLimit() const
    {
        return m_limit;
    }

    uint64_t ProbeCache::getMemoryBytes() const
    {
        return m_memoryBytes;
    }

    uint64_t ProbeCache::getMemoryBytes(const ProbeBlock& block) const
    {
        const auto found = m_blocks.find(block);
        return found != m_blocks.end() ? found->second.bytes : 0;
    }

    uint64_t ProbeCache::getNewBytes() const
    {
        uint64_t bytes = 0;

        for(const auto& [block, data] : m_blocks)
            bytes += data.isNew() || data.writes > 0 ? data.bytes : 0;

        return bytes;
    }
} //namespace vlx::engine
