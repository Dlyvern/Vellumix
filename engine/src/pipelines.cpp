#include "engine/pipelines.hpp"

#include "engine/scene_renderer.hpp"
#include "engine/upscaler.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

namespace vlx::engine
{
    Pipelines::Pipelines(gpu::Device& device, SceneRenderer& sceneRenderer, Upscaler& upscaler, std::function<void()> askForEffects) : m_device(device), m_sceneRenderer(sceneRenderer), m_upscaler(upscaler), m_askForEffects(std::move(askForEffects))
    {

    }

    void Pipelines::setAutomatic(bool automatic)
    {
        m_isAutomatic = automatic;
    }

    bool Pipelines::isAutomatic() const
    {
        return m_isAutomatic;
    }

    void Pipelines::setWhenMissing(WhenMissing whenMissing)
    {
        m_sceneRenderer.setWhenMissing(whenMissing);
    }

    WhenMissing Pipelines::getWhenMissing() const
    {
        return m_sceneRenderer.getWhenMissing();
    }

    void Pipelines::setCoreLimit(uint32_t limit)
    {
        m_device.setPipelineCoreLimit(limit);
    }

    uint32_t Pipelines::getCoreLimit() const
    {
        return m_device.getPipelineCoreLimit();
    }

    void Pipelines::prepareEffects()
    {
        if(!std::exchange(m_hasAskedForEffects, true))
            m_askForEffects();
    }

    void Pipelines::prepareUnusedEffects()
    {
        m_preparesUnused = true;
    }

    void Pipelines::prepare(Scene& scene)
    {
        m_sceneRenderer.prepareScene(scene);
    }

    bool Pipelines::prepare(MeshId mesh)
    {
        return m_sceneRenderer.prepareMesh(mesh);
    }

    bool Pipelines::prepare(MaterialId material)
    {
        return m_sceneRenderer.prepareMaterial(material);
    }

    bool Pipelines::prepare(const assets::MaterialFile& material, ProgramId program)
    {
        return m_sceneRenderer.prepareMaterial(material, program);
    }

    bool Pipelines::isReady() const
    {
        const bool needsEffects = m_isAutomatic || m_hasAskedForEffects;
        return (m_areEffectsReady || !needsEffects) && canUpscale() && !m_sceneRenderer.isPreparing();
    }

    const PipelineProgress& Pipelines::getProgress() const
    {
        return m_progress;
    }

    void Pipelines::setReporting(bool reporting)
    {
        m_isReporting = reporting;
    }

    bool Pipelines::isReporting() const
    {
        return m_isReporting;
    }

    Events& Pipelines::events()
    {
        return m_events;
    }

    void Pipelines::update(bool usesFsr)
    {
        m_usesFsr = usesFsr;

        if(m_isAutomatic)
            prepareEffects();

        if(m_isAutomatic && m_areEffectsReady && !std::exchange(m_hasAskedForUnused, true))
            m_sceneRenderer.prepareUnusedLooks();

        const bool wantsUpscaler = m_hasAskedForEffects && (usesFsr || (m_preparesUnused && m_areEffectsReady));

        if(wantsUpscaler && !std::exchange(m_hasAskedForUpscaler, true))
            m_upscaler.preparePipelines(m_device);

        const uint32_t left = m_device.getWaitingPipelineCount();
        m_isUpscalerReady = m_isUpscalerReady || (m_hasAskedForUpscaler && m_upscaler.isReady(m_device));
        m_areEffectsReady = m_areEffectsReady || (m_hasAskedForEffects && left == 0);
        m_canShowPicture = m_canShowPicture || m_areEffectsReady || !m_isAutomatic;
        m_progress.update(left);

        reportMissing();
    }

    bool Pipelines::canShowPicture() const
    {
        return m_canShowPicture;
    }

    bool Pipelines::canUpscale() const
    {
        return m_isUpscalerReady || !m_usesFsr || !m_isAutomatic;
    }

    void Pipelines::reportMissing()
    {
        for(std::string& material : m_sceneRenderer.takeMaterialsNotReady())
        {
            if(!m_isReporting)
                continue;

            const char* effect = getWhenMissing() == WhenMissing::Wait ? "the picture waited for it" : "its objects appear a little later";
            VLX_WARN("The shader of the material \"{}\" was not ready while playing, {}. Prepare it earlier with engine::Pipelines::prepare", material, effect);
            m_events.send(ShaderNotReady{std::move(material)});
        }

        m_events.deliver();
    }
} //namespace vlx::engine
