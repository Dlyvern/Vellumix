#ifndef VLX_ENGINE_PROBE_ARCHIVE_HPP
#define VLX_ENGINE_PROBE_ARCHIVE_HPP

#include "probe_file.hpp"
#include "probe_renderer.hpp"
#include "probe_storage.hpp"
#include "render_scene.hpp"
#include "world_look.hpp"

#include "engine/asset_store.hpp"
#include "engine/streaming/file_streamer.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/math/aabb.hpp"

#include <memory>
#include <vector>

namespace vlx::engine
{
    class ProbeArchive
    {
    public:
        ProbeArchive(FileStreamer& streamer, core::ThreadPool& threadPool);

        void open(const ProbeFile& file, ProbeRenderer& probes);
        void close(ProbeRenderer& probes);
        void update(ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets, bool isLoading);
        void save(const ProbeFile& file, ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets);

        bool isWaiting() const;

    private:
        void compare(ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets, bool isLoading);
        void compareNewCells(ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets);

        FileStreamer& m_streamer;
        core::ThreadPool& m_threadPool;

        std::unique_ptr<ProbeStorage> m_storage;
        std::vector<std::unique_ptr<ProbeStorage>> m_closing;
        WorldLook m_known;
        bool m_wasActive{false};
        bool m_wantsToRead{false};
        bool m_wantsToCompare{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_ARCHIVE_HPP
