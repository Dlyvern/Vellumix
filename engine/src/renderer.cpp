#include "engine/renderer.hpp"

#include "local_exposure.hpp"
#include "post_process_blend.hpp"

#include "engine/motion_vectors.hpp"
#include "engine/temporal_anti_aliasing.hpp"

#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <utility>

namespace vlx::engine
{
    std::unique_ptr<Renderer> Renderer::create(gpu::Device& device, graph::RenderGraph& graph, AssetStore& assets, FileStreamer& streamer, core::ThreadPool& threadPool, graph::TargetHandle output)
    {
        constexpr gpu::Format colorFormat = gpu::Format::RGBA16Sfloat;
        const gpu::Format outputFormat = graph.getFormat(output);

        std::unique_ptr<Renderer> renderer(new Renderer(device, graph));
        renderer->m_sceneRenderer = SceneRenderer::create(device, assets, streamer, threadPool, colorFormat, graph::RenderGraph::k_depthFormat);
        renderer->m_skyRenderer = SkyRenderer::create(colorFormat);
        renderer->m_autoExposure = AutoExposure::create(device);
        renderer->m_bloom = Bloom::create(colorFormat);
        renderer->m_localExposure = LocalExposure::create();
        renderer->m_tonemapper = Tonemapper::create(outputFormat);
        renderer->m_motionVectors = MotionVectors::create(outputFormat);
        renderer->m_temporalAntiAliasing = TemporalAntiAliasing::create(colorFormat);
        renderer->m_upscaler = Upscaler::create(device);

        if(!renderer->m_sceneRenderer || !renderer->m_skyRenderer || !renderer->m_autoExposure || !renderer->m_bloom || !renderer->m_localExposure)
            return nullptr;

        if(!renderer->m_tonemapper || !renderer->m_motionVectors || !renderer->m_temporalAntiAliasing || !renderer->m_upscaler)
            return nullptr;

        renderer->m_sceneRenderer->setSky(renderer->m_skyRenderer.get());
        renderer->m_tonemapper->setLocalExposure(renderer->m_localExposure.get());
        renderer->m_pipelines = std::make_unique<Pipelines>(device, *renderer->m_sceneRenderer, *renderer->m_upscaler, [renderer = renderer.get()] { renderer->preparePipelines(); });
        renderer->m_color = graph.createTarget({"Scene color", colorFormat, graph.getExtent(output)});
        renderer->addPasses(output);

        return renderer;
    }

    Renderer::Renderer(gpu::Device& device, graph::RenderGraph& graph) : m_device(device), m_graph(graph)
    {

    }

    Renderer::~Renderer() = default;

    void Renderer::addPasses(graph::TargetHandle output)
    {
        m_output = output;

        auto emptyPass = std::make_unique<graph::RenderGraphPass>();
        emptyPass->name = "Preparing";
        emptyPass->color = output;
        emptyPass->clear = {0.013f, 0.015f, 0.019f, 1.0f};
        m_emptyPasses = m_graph.beginGroup();
        m_graph.addPass(std::move(emptyPass));

        m_lightingPasses = m_graph.beginGroup();
        m_skyRenderer->addLightingPasses(m_graph);
        m_sceneRenderer->addLightingPasses(m_graph, m_color);

        m_picturePasses = m_graph.beginGroup();
        const graph::TargetHandle depth = m_sceneRenderer->getDepthTarget();
        m_sceneRenderer->addPasses(m_graph);
        m_skyRenderer->addSkyPasses(m_graph, m_color, depth);
        m_motionVectors->addPasses(m_graph, depth);

        const graph::TargetHandle motion = m_motionVectors->getMotionTarget();
        m_sceneRenderer->addObjectMotionPass(m_graph, motion);
        m_sceneRenderer->addScreenRayPasses(m_graph, motion);
        m_sceneRenderer->addFogPass(m_graph);
        m_sceneRenderer->addTranslucentPasses(m_graph, motion);

        const ScreenMotion& screenMotion = m_sceneRenderer->getScreenMotion();
        m_temporalAntiAliasing->addPasses(m_graph, m_color, screenMotion);
        m_autoExposure->addPasses(m_graph, m_color);
        m_upscaler->addPasses(m_graph, m_color, screenMotion, output);
        m_bloom->addPasses(m_graph, m_color);
        m_localExposure->addPasses(m_graph, m_color);

        m_outputPasses = m_graph.beginGroup();
        m_tonemapper->addPasses(m_graph, m_color, output);
        m_motionVectors->addViewPass(m_graph, output, screenMotion);
        m_graph.endGroup();
    }

    void Renderer::setScene(Scene* scene)
    {
        m_scene = scene;
        m_sceneRenderer->setScene(scene);
        m_skyRenderer->setScene(scene);
    }

    void Renderer::setCamera(const Camera* camera)
    {
        m_camera = camera;
        m_sceneRenderer->setCamera(camera);
        m_skyRenderer->setCamera(camera);
        m_autoExposure->setCamera(camera);
        m_motionVectors->setCamera(camera);
        m_temporalAntiAliasing->setCamera(camera);
        m_upscaler->setCamera(camera);
    }

    void Renderer::setSettings(const Settings& settings)
    {
        if(settings.upscalingMethod != m_settings.upscalingMethod)
            m_upscaler->setMethod(settings.upscalingMethod);

        m_settings = settings;
    }

    const Settings& Renderer::getSettings() const
    {
        return m_settings;
    }

    void Renderer::setDebugView(DebugView view)
    {
        m_debugView = view;
    }

    DebugView Renderer::getDebugView() const
    {
        return m_debugView;
    }

    void Renderer::setEnabled(bool enabled)
    {
        m_enabled = enabled;
        updateGroups();
    }

    bool Renderer::isEnabled() const
    {
        return m_enabled;
    }

    void Renderer::holdPicture(bool hold)
    {
        m_wantsHold = hold;
    }

    bool Renderer::isPicturePaused() const
    {
        return m_picturePaused || isHolding();
    }

    Renderer::PictureSize Renderer::getPictureSize() const
    {
        return {m_graph.getExtent(m_color), m_graph.getExtent(m_output)};
    }

    bool Renderer::isHolding() const
    {
        return m_wantsHold && !m_picturePaused && m_lastPicture == getPictureSize();
    }

    void Renderer::preparePipelines() const
    {
        m_sceneRenderer->preparePipelines(m_device);
        m_skyRenderer->preparePipelines(m_device);
        m_autoExposure->preparePipelines(m_device);
        m_bloom->preparePipelines(m_device);
        m_localExposure->preparePipelines(m_device);
        m_tonemapper->preparePipelines(m_device);
        m_motionVectors->preparePipelines(m_device);
        m_temporalAntiAliasing->preparePipelines(m_device);
    }

    bool Renderer::usesFsr() const
    {
        return m_settings.upscaling != Upscaling::Off && m_upscaler->getMethod() == UpscalingMethod::Fsr;
    }

    ColorGradingSettings Renderer::findColorGrading() const
    {
        return m_scene && m_camera ? blendColorGrading(*m_scene, m_camera->getPosition(), m_settings.colorGrading) : m_settings.colorGrading;
    }

    float Renderer::adaptExposure(float seconds)
    {
        m_autoExposure->setSettings(m_settings.autoExposure);
        m_autoExposure->setMeasuring(m_debugView == DebugView::Lit || m_debugView == DebugView::LocalExposure);
        m_settings.exposure = m_autoExposure->adapt(m_settings.exposure, seconds);

        return m_settings.exposure;
    }

    void Renderer::update(float seconds)
    {
        const bool wasPicturePaused = std::exchange(m_picturePaused, m_sceneRenderer->isPicturePaused());

        if(wasPicturePaused && !m_picturePaused)
            resetHistory();

        m_pipelines->update(usesFsr());

        const bool showsMap = m_debugView == DebugView::LocalExposure;
        const DebugView sceneView = showsMap ? DebugView::Lit : m_debugView;
        const bool lit = sceneView == DebugView::Lit;
        const bool lighting = showsLighting(m_debugView);

        m_upscaler->setMode(lighting && m_pipelines->canUpscale() ? m_settings.upscaling : Upscaling::Off);
        m_upscaler->setPictureScale(lighting ? static_cast<float>(m_settings.renderScale) / 100.0f : 1.0f);
        m_upscaler->setSharpness(m_settings.sharpness);
        m_graph.resizeTarget(m_color, m_upscaler->getRenderExtent(m_graph.getExtent(m_output)));
        updateGroups();

        const float passedSeconds = isHolding() ? 0.0f : seconds;
        const bool upscales = m_upscaler->getMode() != Upscaling::Off;
        const AntiAliasing antiAliasing = lighting && !upscales ? m_settings.antiAliasing : AntiAliasing::Off;

        m_temporalAntiAliasing->setEnabled(antiAliasing == AntiAliasing::Taa);
        m_temporalAntiAliasing->setSharpness(m_settings.sharpness);

        m_bloom->setColor(m_upscaler->getResult());
        m_bloom->setSettings(m_settings.bloom);
        m_bloom->setVisible(lit);

        m_localExposure->setInput(m_upscaler->getResult());
        m_localExposure->setSettings(lit ? m_settings.localExposure : LocalExposureSettings::off());
        m_localExposure->setMapVisible(showsMap);

        m_tonemapper->setInput(m_upscaler->getResult());
        m_tonemapper->setCurve(m_settings.tonemapCurve);
        m_tonemapper->setColorGrading(lit ? findColorGrading() : ColorGradingSettings{});
        m_tonemapper->setFxaa(antiAliasing == AntiAliasing::Fxaa);

        m_sceneRenderer->setDebugView(sceneView);
        m_sceneRenderer->setReflectionSettings(m_settings.reflections);
        m_sceneRenderer->setBouncedLightSettings(m_settings.bouncedLight);
        m_sceneRenderer->setJitter(upscales ? m_upscaler->getJitter() : m_temporalAntiAliasing->getJitter());
        m_sceneRenderer->setTextureBias(upscales ? m_upscaler->getTextureBias() : m_temporalAntiAliasing->getTextureBias());
        m_sceneRenderer->setAmbientIlluminance(math::Vec3(m_settings.ambient));
        m_sceneRenderer->setEmissiveStrength(m_settings.emissiveStrength);
        m_sceneRenderer->setTextureStreaming(m_settings.textureStreaming.enabled);
        m_sceneRenderer->setModelDetail(m_settings.modelDetail);
        m_sceneRenderer->setFarDetail(m_settings.farDetail);
        m_sceneRenderer->setShadowSettings(m_settings.shadows);
        m_sceneRenderer->setContactShadowSettings(m_settings.contactShadows);
        m_sceneRenderer->setProbeSettings(m_settings.probes);
        m_sceneRenderer->setAmbientOcclusionSettings(m_settings.ambientOcclusion);
        m_sceneRenderer->setFogSettings(m_settings.fog);
        m_sceneRenderer->advance(passedSeconds);

        m_skyRenderer->setSettings(m_settings.sky);
        m_skyRenderer->setVisible(lighting);
        m_skyRenderer->advance(passedSeconds);

        m_motionVectors->setEnabled(upscales || m_temporalAntiAliasing->isEnabled() || m_sceneRenderer->usesReflections() || m_sceneRenderer->usesBouncedLight());
        m_motionVectors->setVisible(m_debugView == DebugView::Motion);
        m_sceneRenderer->setObjectMotion(m_motionVectors->isEnabled() || m_motionVectors->isVisible());
        m_sceneRenderer->setTranslucentMotion(upscales || m_temporalAntiAliasing->isEnabled() || m_motionVectors->isVisible());
    }

    void Renderer::resetHistory()
    {
        m_autoExposure->resetHistory();
        m_temporalAntiAliasing->resetHistory();
        m_upscaler->resetHistory();
        m_sceneRenderer->resetHistory();
        m_skyRenderer->resetHistory();
    }

    UpscalingMethod Renderer::getUpscalingMethod() const
    {
        return m_upscaler->getMethod();
    }

    SceneRenderer& Renderer::getSceneRenderer()
    {
        return *m_sceneRenderer;
    }

    Pipelines& Renderer::getPipelines()
    {
        return *m_pipelines;
    }

    void Renderer::updateGroups()
    {
        const bool isReady = m_pipelines->canShowPicture();
        const bool showsPicture = m_enabled && isReady && !m_picturePaused;
        const bool isNewPicture = showsPicture && !isHolding();

        m_graph.setEnabled(m_emptyPasses, m_enabled && !isReady);
        m_graph.setEnabled(m_lightingPasses, m_enabled && isReady && !isHolding());
        m_graph.setEnabled(m_picturePasses, isNewPicture);
        m_graph.setEnabled(m_outputPasses, showsPicture);

        if(isNewPicture)
            m_lastPicture = getPictureSize();
    }
} //namespace vlx::engine
