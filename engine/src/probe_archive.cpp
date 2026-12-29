#include "probe_archive.hpp"

#include "scene_look.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <utility>

namespace vlx::engine
{
    ProbeArchive::ProbeArchive(FileStreamer& streamer, core::ThreadPool& threadPool) : m_streamer(streamer), m_threadPool(threadPool)
    {

    }

    void ProbeArchive::open(const ProbeFile& file, ProbeRenderer& probes)
    {
        close(probes);

        m_storage = std::make_unique<ProbeStorage>(m_streamer, m_threadPool, file);
        m_wantsToRead = true;
        m_wantsToCompare = true;
        probes.setStorage(m_storage.get());
    }

    void ProbeArchive::close(ProbeRenderer& probes)
    {
        probes.forgetPictures();
        probes.setStorage(nullptr);

        if(m_storage)
            m_closing.push_back(std::move(m_storage));

        m_wantsToRead = false;
        m_wantsToCompare = false;
    }

    void ProbeArchive::update(ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets, bool isLoading)
    {
        for(const std::unique_ptr<ProbeStorage>& storage : m_closing)
            storage->update(nullptr);

        std::erase_if(m_closing, [](const std::unique_ptr<ProbeStorage>& storage) { return !storage->isWriting(); });

        if(m_wantsToRead && m_closing.empty())
        {
            m_wantsToRead = false;
            m_storage->open();
        }

        if(m_wantsToCompare && !m_wantsToRead && !m_storage->isOpening())
            compare(probes, scene, assets, isLoading);

        if(!m_wantsToCompare && probes.wantsToSaveSettled())
            probes.saveSettled(scene.makeLook(assets));
    }

    void ProbeArchive::compare(ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets, bool isLoading)
    {
        const uint32_t savedCount = m_storage->getPhotoCount();

        if(savedCount == 0)
        {
            m_wantsToCompare = false;
            return;
        }

        if(isLoading)
            return;

        const SceneLook look = scene.makeLook(assets);
        const std::vector<math::AABB> differences = m_storage->getScene().findDifferences(look);

        probes.forget(differences);
        m_storage->setScene(look);
        m_wantsToCompare = false;

        VLX_INFO("Light probes: {} saved places, {} differences in the scene, {} places look again", savedCount, differences.size(), savedCount - m_storage->getPhotoCount());
    }

    void ProbeArchive::save(const ProbeFile& file, ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets)
    {
        if(isWaiting())
            return;

        if(m_storage)
        {
            m_storage->moveTo(file);
        }
        else
        {
            m_closing.clear();
            m_storage = std::make_unique<ProbeStorage>(m_streamer, m_threadPool, file);
            probes.setStorage(m_storage.get());
        }

        probes.savePictures(scene.makeLook(assets));
    }

    bool ProbeArchive::isWaiting() const
    {
        return m_wantsToCompare;
    }
} //namespace vlx::engine
