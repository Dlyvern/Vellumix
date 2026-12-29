#ifndef VLX_ENGINE_PROBE_LOADER_HPP
#define VLX_ENGINE_PROBE_LOADER_HPP

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_file.hpp"
#include "probe_index.hpp"

#include "engine/streaming/file_streamer.hpp"

#include <cstdint>
#include <functional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    struct ProbeRoom
    {
        uint64_t maxBytes{0};
        bool keepsNew{true};
    };

    class ProbeLoader
    {
    public:
        explicit ProbeLoader(FileStreamer& streamer);

        void update(const ProbeFile& file, ProbeIndex& index, ProbeCache& cache, std::span<const ProbeWish> wishes, const ProbeRoom& room, const std::function<bool(const ProbeBlock&)>& isWritten, double time);
        void clear();

        bool isLoading(const ProbeBlock& block) const;

    private:
        using Places = std::vector<ProbeCache::Pictures>;

        struct Request
        {
            StreamRequest<Places> photos;
            StreamRequest<Places> lights;

            bool isReady() const;
        };

        void takeFinished(ProbeIndex& index, ProbeCache& cache, bool keepsNew, double time);
        void add(const ProbeBlock& block, Request& request, ProbeIndex& index, ProbeCache& cache, bool keepsNew, double time);
        Request start(const ProbeFile& file, const ProbeKind& kind, const ProbeWish& wish, bool hasLights);

        FileStreamer& m_streamer;
        std::unordered_map<ProbeBlock, Request, ProbeBlockHash> m_requests;
        std::unordered_set<ProbeBlock, ProbeBlockHash> m_kept;
        double m_keptTime{0.0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_LOADER_HPP
