#include "probe_storage.hpp"

#include <chrono>
#include <utility>
#include <vector>

namespace vlx::engine
{
    ProbeStorage::ProbeStorage(FileStreamer& streamer, core::ThreadPool& threadPool, const ProbeFile& file) : m_threadPool(threadPool), m_file(file), m_wantedFile(file), m_loader(streamer), m_writer(threadPool)
    {

    }

    ProbeStorage::~ProbeStorage()
    {
        m_loader.clear();

        while(m_writer.isBusy())
        {
            m_writer.wait();
            update(nullptr);
        }
    }

    void ProbeStorage::open()
    {
        m_reading = m_threadPool.submit([file = m_file] { return file.readIndex(); });
    }

    bool ProbeStorage::isOpening() const
    {
        return m_reading.valid();
    }

    void ProbeStorage::update(ProbeCache* cache)
    {
        if(m_reading.valid() && m_reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            if(std::optional<ProbeIndex> index = m_reading.get())
            {
                m_index = std::move(*index);
                m_writer.markSaved(m_index);
            }
        }

        m_writer.update(m_file, m_index, cache, [this](const ProbeBlock& block) { return m_loader.isLoading(block); });
    }

    void ProbeStorage::load(const ProbeKind& kind, ProbeCache& cache, std::span<const ProbeWish> wishes, const ProbeRoom& room, double time)
    {
        if(!findIndex(kind) || cache.getLimit() == 0)
        {
            m_loader.clear();
            return;
        }

        m_loader.update(m_file, m_index, cache, wishes, room, [this](const ProbeBlock& block) { return m_writer.isWriting(block); }, time);
    }

    void ProbeStorage::stopLoading()
    {
        m_loader.clear();
    }

    void ProbeStorage::forget(const math::AABB& area)
    {
        m_index.forget(area);
        m_writer.forget(area, m_index.getKind().spacing);
    }

    void ProbeStorage::setScene(const WorldLook& scene)
    {
        m_index.setScene(scene);
    }

    void ProbeStorage::save(const ProbeKind& kind, const ProbeLighting& lighting, const WorldLook& scene, ProbeCache& cache, double changedBefore)
    {
        std::vector<ProbeCache::Changes> changes;

        for(const ProbeBlock& block : cache.findChanged(changedBefore))
        {
            ProbeCache::Changes blockChanges = cache.startWriting(block, lighting);

            if(!blockChanges.places.empty())
                changes.push_back(std::move(blockChanges));
        }

        if(changes.empty() && (kind != m_index.getKind() || m_index.getBlocks().empty()))
            return;

        if(kind != m_index.getKind())
        {
            m_loader.clear();
            m_index = ProbeIndex(kind, scene);
            m_writer.replaceEverything();
        }

        m_index.setScene(scene);
        m_writer.add(std::move(changes), lighting);
    }

    void ProbeStorage::saveFill(ProbeFillResult fill)
    {
        m_writer.addFill(std::move(fill));
    }

    void ProbeStorage::moveTo(const ProbeFile& file)
    {
        if(m_wantedFile == file)
            return;

        m_wantedFile = file;
        m_writer.copyTo(file);
    }

    bool ProbeStorage::isWriting() const
    {
        return m_writer.isBusy();
    }

    void ProbeStorage::forgetFailure()
    {
        m_writer.forgetFailure();
    }

    bool ProbeStorage::hasFailed() const
    {
        return m_writer.hasFailed();
    }

    const ProbeFile& ProbeStorage::getFile() const
    {
        return m_wantedFile;
    }

    const ProbeIndex* ProbeStorage::findIndex(const ProbeKind& kind) const
    {
        return !m_reading.valid() && m_index.getKind() == kind ? &m_index : nullptr;
    }

    const WorldLook& ProbeStorage::getScene() const
    {
        return m_index.getScene();
    }

    uint32_t ProbeStorage::getPhotoCount() const
    {
        return m_index.getPhotoCount();
    }
} //namespace vlx::engine
