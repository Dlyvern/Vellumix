#ifndef VLX_ENGINE_PROBE_STORAGE_HPP
#define VLX_ENGINE_PROBE_STORAGE_HPP

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_file.hpp"
#include "probe_fill_result.hpp"
#include "probe_index.hpp"
#include "probe_light.hpp"
#include "probe_loader.hpp"
#include "probe_writer.hpp"
#include "world_look.hpp"

#include "engine/streaming/file_streamer.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <future>
#include <optional>
#include <span>

namespace vlx::engine
{
    class ProbeStorage
    {
    public:
        ProbeStorage(FileStreamer& streamer, core::ThreadPool& threadPool, const ProbeFile& file);
        ~ProbeStorage();
        ProbeStorage(const ProbeStorage&) = delete;
        ProbeStorage& operator=(const ProbeStorage&) = delete;

        void open();
        bool isOpening() const;

        void update(ProbeCache* cache);
        void load(const ProbeKind& kind, ProbeCache& cache, std::span<const ProbeWish> wishes, const ProbeRoom& room, double time);
        void stopLoading();
        void forget(const math::AABB& area);

        void setScene(const WorldLook& scene);
        void save(const ProbeKind& kind, const ProbeLighting& lighting, const WorldLook& scene, ProbeCache& cache, double changedBefore);
        void saveFill(ProbeFillResult fill);
        void moveTo(const ProbeFile& file);

        bool isWriting() const;
        void forgetFailure();
        bool hasFailed() const;

        const ProbeFile& getFile() const;
        const ProbeIndex* findIndex(const ProbeKind& kind) const;
        const WorldLook& getScene() const;
        uint32_t getPhotoCount() const;

    private:
        core::ThreadPool& m_threadPool;

        ProbeFile m_file;
        ProbeFile m_wantedFile;
        ProbeIndex m_index;
        ProbeLoader m_loader;
        ProbeWriter m_writer;
        std::future<std::optional<ProbeIndex>> m_reading;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_STORAGE_HPP
