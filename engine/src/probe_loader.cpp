#include "probe_loader.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace vlx::engine
{
    ProbeLoader::ProbeLoader(FileStreamer& streamer) : m_streamer(streamer)
    {

    }

    bool ProbeLoader::Request::isReady() const
    {
        return photos.isReady() && (!lights.isActive() || lights.isReady());
    }

    void ProbeLoader::update(const ProbeFile& file, ProbeIndex& index, ProbeCache& cache, std::span<const ProbeWish> wishes, const ProbeRoom& room, const std::function<bool(const ProbeBlock&)>& isWritten, double time)
    {
        takeFinished(index, cache, room.keepsNew, time);
        m_kept.clear();
        m_keptTime = time;

        const uint64_t limit = std::min(room.maxBytes, cache.getLimit());
        uint64_t left = limit - (room.keepsNew ? std::min(cache.getNewBytes(), limit) : 0);

        for(const ProbeWish& wish : wishes)
        {
            const ProbeIndex::Block* saved = index.find(wish.block);

            if(!saved || m_kept.contains(wish.block))
                continue;

            const uint64_t bytes = std::max(ProbeCache::k_emptyBlockBytes + saved->photoBytes + saved->lightBytes, cache.getMemoryBytes(wish.block));

            if(bytes > left && !m_kept.empty())
                break;

            left -= std::min(bytes, left);
            m_kept.insert(wish.block);
            cache.use(wish.block, time);

            if((saved->photos & ~cache.getPhotos(wish.block)).none())
                continue;

            const auto request = m_requests.find(wish.block);

            if(request != m_requests.end())
            {
                request->second.photos.setDistance(wish.distance);
                request->second.lights.setDistance(wish.distance);
            }
            else if(!isWritten(wish.block))
            {
                m_requests.emplace(wish.block, start(file, index.getKind(), wish, saved->lights.any()));
            }
        }

        std::erase_if(m_requests, [this](const auto& request) { return !m_kept.contains(request.first); });
    }

    void ProbeLoader::clear()
    {
        m_requests.clear();
        m_kept.clear();
    }

    bool ProbeLoader::isLoading(const ProbeBlock& block) const
    {
        return m_requests.contains(block);
    }

    ProbeLoader::Request ProbeLoader::start(const ProbeFile& file, const ProbeKind& kind, const ProbeWish& wish, bool hasLights)
    {
        const StreamPriority priority{wish.distance, StreamRank::Light};
        const ProbeBlock block = wish.block;

        Request request;
        request.photos = m_streamer.load<Places>({file.getPhotoPath(kind, block)}, priority, [kind, block](std::span<const std::byte> bytes) { return ProbeFile::unpackPhotos(kind, block, bytes); });

        if(hasLights)
            request.lights = m_streamer.load<Places>({file.getLightPath(kind, block)}, priority, [kind, block](std::span<const std::byte> bytes) { return ProbeFile::unpackLights(kind, block, bytes); });

        return request;
    }

    void ProbeLoader::takeFinished(ProbeIndex& index, ProbeCache& cache, bool keepsNew, double time)
    {
        for(auto request = m_requests.begin(); request != m_requests.end();)
        {
            if(!request->second.isReady())
            {
                ++request;
                continue;
            }

            add(request->first, request->second, index, cache, keepsNew, time);
            request = m_requests.erase(request);
        }
    }

    void ProbeLoader::add(const ProbeBlock& block, Request& request, ProbeIndex& index, ProbeCache& cache, bool keepsNew, double time)
    {
        const ProbeIndex::Block* saved = index.find(block);

        if(!saved)
            return;

        ProbeIndex::Block found = *saved;
        found.photos.reset();
        found.lights.reset();

        Places places = request.photos.take().value_or(Places());
        std::erase_if(places, [saved](const ProbeCache::Pictures& place) { return !saved->photos[ProbeBlock::getIndex(place.cell)]; });

        std::vector<ProbeCache::Pictures*> byIndex(ProbeBlock::k_placeCount, nullptr);
        uint64_t bytes = 0;

        for(ProbeCache::Pictures& place : places)
        {
            const uint32_t i = ProbeBlock::getIndex(place.cell);
            byIndex[i] = &place;
            found.photos.set(i);
            bytes += ProbeCache::getBytes(place.words->size());
        }

        for(ProbeCache::Pictures& lit : request.lights.take().value_or(Places()))
        {
            const uint32_t i = ProbeBlock::getIndex(lit.cell);

            if(!saved->lights[i] || !byIndex[i] || byIndex[i]->position != lit.position)
                continue;

            byIndex[i]->light = std::move(lit.light);
            found.lights.set(i);
        }

        const size_t missing = saved->photos.count() - found.photos.count();

        if(missing > 0)
            VLX_WARN("{} saved light probes are damaged or missing, they look again", missing);

        if(found.photos != saved->photos || found.lights != saved->lights)
            index.set(block, found);

        cache.makeRoom(ProbeCache::k_emptyBlockBytes + bytes, m_keptTime, !keepsNew);
        cache.add(block, std::move(places), time);
    }
} //namespace vlx::engine
