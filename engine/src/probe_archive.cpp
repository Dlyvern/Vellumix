#include "probe_archive.hpp"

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

        m_known = {};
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

        for(const auto& [place, look] : scene.getLeftLooks())
            m_known.setCell(place, look);

        if(probes.isActive() && !std::exchange(m_wasActive, probes.isActive()) && m_storage)
            m_wantsToCompare = true;

        m_wasActive = probes.isActive();

        if(!m_wantsToCompare)
            compareNewCells(probes, scene, assets);
        else if(!m_wantsToRead && !m_storage->isOpening())
            compare(probes, scene, assets, isLoading);

        if(m_wantsToCompare || !probes.wantsToSaveSettled())
            return;

        m_known.update(scene.makeLook(assets));
        probes.saveSettled(m_known);
    }

    void ProbeArchive::compare(ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets, bool isLoading)
    {
        const uint32_t savedCount = m_storage->getPhotoCount();

        if(savedCount == 0)
        {
            m_known = scene.makeLook(assets);
            m_wantsToCompare = false;
            return;
        }

        if(isLoading)
            return;

        const WorldLook look = scene.makeLook(assets);
        m_known = m_storage->getScene();
        const std::vector<math::AABB> differences = m_known.findDifferences(look);

        probes.forget(differences);

        if(m_storage->getPhotoCount() == 0)
            m_known = look;
        else
            m_known.update(look);

        m_storage->setScene(m_known);
        m_wantsToCompare = false;

        VLX_INFO("Light probes: {} saved places, {} differences in the scene, {} places look again", savedCount, differences.size(), savedCount - m_storage->getPhotoCount());
    }

    void ProbeArchive::compareNewCells(ProbeRenderer& probes, const RenderScene& scene, const AssetStore& assets)
    {
        if(!probes.isActive() || scene.getArrivedCells().getNew().empty())
            return;

        const WorldLook::Cells looks = scene.makeNewLooks(assets);
        probes.forget(m_known.findCellDifferences(looks));

        for(const auto& [place, look] : looks)
            m_known.setCell(place, look);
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

        m_known.update(scene.makeLook(assets));
        probes.savePictures(m_known);
    }

    bool ProbeArchive::isWaiting() const
    {
        return m_wantsToCompare;
    }
} //namespace vlx::engine
