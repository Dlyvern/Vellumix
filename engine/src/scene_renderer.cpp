#include "engine/scene_renderer.hpp"

#include "engine/sky_renderer.hpp"

#include "ambient_occlusion.hpp"
#include "draw_counters.hpp"
#include "draw_list.hpp"
#include "gpu_draw_list.hpp"
#include "light_clusters.hpp"
#include "object_motion.hpp"
#include "probe_renderer.hpp"
#include "reflections.hpp"
#include "render_scene.hpp"
#include "shadow_renderer.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;
        constexpr size_t k_maxProbeLights = 256;
        constexpr float k_prepassDepthBias = 2.0f;

        struct SceneGpuData
        {
            math::Vec3 sunDirection{0.0f, 1.0f, 0.0f};
            float exposure{1.0f};
            math::Vec3 sunIlluminance{0.0f};
            uint32_t debugView{0};
            math::Vec3 ambientIlluminance{0.0f};
            uint32_t lightCount{0};
            math::Vec3 cameraPosition{0.0f};
            float clusterSliceScale{0.0f};
            math::Vec3 cameraForward{0.0f, 0.0f, -1.0f};
            float clusterSliceBias{0.0f};
            math::Vec2 clusterTileScale{0.0f};
            uint64_t shadows{0};
            uint64_t lights{0};
            uint64_t lightClusters{0};
            uint64_t lightIndices{0};
            math::Vec2 cloudShadowOrigin{0.0f};
            math::Vec3 skyScale{0.0f};
            uint32_t iblTexture{k_noTexture};
            float cloudShadowScale{0.0f};
            uint32_t cloudShadowTexture{k_noTexture};
            uint64_t probes{0};
            uint64_t probeLights{0};
            uint32_t probeLightCount{0};
            uint32_t occlusionTexture{k_noTexture};
            float textureBias{0.0f};
        };

        static_assert(offsetof(SceneGpuData, clusterTileScale) == 80 && offsetof(SceneGpuData, shadows) == 88 && offsetof(SceneGpuData, lights) == 96 && offsetof(SceneGpuData, cloudShadowOrigin) == 120 && offsetof(SceneGpuData, skyScale) == 128 && offsetof(SceneGpuData, cloudShadowTexture) == 148 && offsetof(SceneGpuData, probes) == 152 && offsetof(SceneGpuData, probeLightCount) == 168 && offsetof(SceneGpuData, occlusionTexture) == 172 && offsetof(SceneGpuData, textureBias) == 176, "SceneGpuData must match the shader SceneData block");

        bool isVisible(const math::Frustum& frustum, const LightBounds& bounds)
        {
            return std::all_of(frustum.planes.begin(), frustum.planes.end(), [&bounds](const math::Plane& plane)
            {
                return math::dot(plane.normal, bounds.position) + plane.distance >= -bounds.radius;
            });
        }
    } //namespace

    struct ScenePipelines
    {
        MeshPipelines depth;
        MeshPipelines lit;
        MeshPipelines litWithSurface;
    };

    std::unique_ptr<SceneRenderer> SceneRenderer::create(gpu::Device& device, AssetStore& store, gpu::Format colorFormat, gpu::Format depthFormat)
    {
        constexpr uint64_t k_tileDrawListBytes = 16 * 1024 * 1024;

        auto renderer = std::unique_ptr<SceneRenderer>(new SceneRenderer(device, store));
        renderer->m_shadows = ShadowRenderer::create(device);
        renderer->m_probes = ProbeRenderer::create(device, colorFormat, depthFormat);
        renderer->m_ambientOcclusion = AmbientOcclusion::create();
        renderer->m_reflections = Reflections::create(colorFormat);
        renderer->m_drawList = GpuDrawList::create(device, DrawUnit::TriangleGroups);
        renderer->m_sunDrawList = GpuDrawList::create(device, DrawUnit::TriangleGroups);
        renderer->m_tileDrawList = GpuDrawList::create(device, DrawUnit::WholeItems, k_tileDrawListBytes);
        renderer->m_drawCounters = DrawCounters::create(device);
        renderer->m_objectMotion = ObjectMotion::create(depthFormat);

        ScenePipelines& pipelines = *renderer->m_pipelines;
        pipelines.lit.opaque = makeMeshPipeline();
        pipelines.lit.opaque.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/static_mesh.frag.spv");
        pipelines.lit.opaque.colorFormat = colorFormat;
        pipelines.lit.opaque.depthFormat = depthFormat;

        pipelines.lit.masked = pipelines.lit.opaque;
        pipelines.lit.masked.constants = {{k_alphaMaskConstant, 1}};

        pipelines.litWithSurface.opaque = pipelines.lit.opaque;
        pipelines.litWithSurface.opaque.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/static_mesh_surface.frag.spv");
        pipelines.litWithSurface.opaque.extraColorFormats = Reflections::getSurfaceFormats();

        pipelines.litWithSurface.masked = pipelines.litWithSurface.opaque;
        pipelines.litWithSurface.masked.constants = {{k_alphaMaskConstant, 1}};

        pipelines.depth.opaque = makeMeshPipeline();
        pipelines.depth.opaque.depthFormat = depthFormat;
        pipelines.depth.opaque.depthBiasConstant = k_prepassDepthBias;

        pipelines.depth.masked = pipelines.depth.opaque;
        pipelines.depth.masked.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/shadow_masked.frag.spv");

        if(!renderer->m_shadows || !renderer->m_probes || !renderer->m_ambientOcclusion || !renderer->m_reflections || !renderer->m_drawList || !renderer->m_sunDrawList || !renderer->m_tileDrawList || !renderer->m_drawCounters || !renderer->m_objectMotion)
            return nullptr;

        if(pipelines.lit.opaque.vertexShader.empty() || pipelines.lit.opaque.fragmentShader.empty() || pipelines.litWithSurface.opaque.fragmentShader.empty() || pipelines.depth.masked.fragmentShader.empty())
            return nullptr;

        return renderer;
    }

    SceneRenderer::SceneRenderer(gpu::Device& device, AssetStore& store) : m_assets(store), m_renderScene(std::make_unique<RenderScene>(device)), m_pipelines(std::make_unique<ScenePipelines>()),
    m_lightClusters(std::make_unique<LightClusters>())
    {

    }

    SceneRenderer::~SceneRenderer() = default;

    void SceneRenderer::addPasses(graph::RenderGraph& graph, graph::TargetHandle output)
    {
        m_graph = &graph;
        m_output = output;

        m_shadows->createTargets(graph);
        m_probes->createTargets(graph);
        m_depth = graph.createTarget({"Scene depth", graph::RenderGraph::k_depthFormat, {}, output});
        m_ambientOcclusion->createTargets(graph, m_depth);
        m_reflections->createTargets(graph, output, m_depth);

        auto gatherPass = std::make_unique<graph::RenderGraphPass>();
        gatherPass->name = "Gather scene";
        gatherPass->execute = [this](gpu::CommandList& commands) { gather(commands); };
        graph.addPass(std::move(gatherPass));

        auto cullPass = std::make_unique<graph::RenderGraphPass>();
        cullPass->name = "Culling";
        cullPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered)
                cull(commands, *m_camera);
        };

        graph.addPass(std::move(cullPass));

        auto depthPass = std::make_unique<graph::RenderGraphPass>();
        depthPass->name = "Scene depth";
        depthPass->depth = m_depth;
        depthPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered)
                renderDepth(commands, *m_camera);
        };

        graph.addPass(std::move(depthPass));

        auto sunCullPass = std::make_unique<graph::RenderGraphPass>();
        sunCullPass->name = "Sun culling";
        sunCullPass->reads = {m_depth};
        sunCullPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered)
                cullSunShadows(commands, *m_camera);
        };

        graph.addPass(std::move(sunCullPass));

        auto sunPass = std::make_unique<graph::RenderGraphPass>();
        sunPass->name = "Sun shadows";
        sunPass->depth = m_shadows->getSunAtlas();
        sunPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered)
                m_shadows->renderSun(commands, *m_renderScene, *m_sunDrawList);
        };

        graph.addPass(std::move(sunPass));

        auto localPass = std::make_unique<graph::RenderGraphPass>();
        localPass->name = "Local shadows";
        localPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered)
                m_shadows->renderLocal(commands, *m_renderScene, *m_tileDrawList, *m_drawCounters);
        };

        graph.addPass(std::move(localPass));

        auto wideSunPass = std::make_unique<graph::RenderGraphPass>();
        wideSunPass->name = "Wide sun shadows";
        wideSunPass->depth = m_shadows->getWideSunMap();
        wideSunPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered)
                m_shadows->renderWideSun(commands, *m_renderScene, *m_sunDrawList);
        };

        graph.addPass(std::move(wideSunPass));

        auto probePass = std::make_unique<graph::RenderGraphPass>();
        probePass->name = "Light probes";
        probePass->reads = {m_shadows->getWideSunMap(), m_shadows->getLocalAtlas()};
        probePass->execute = [this](gpu::CommandList& commands)
        {
            if(!m_gathered)
                return;

            if(m_probes->isActive())
                m_probes->fill(commands, *m_renderScene, *m_camera, writeSceneData(commands, *m_camera), *m_tileDrawList, m_drawCounters->getAddress(DrawGroup::Probes));

            m_drawCounters->finish(commands);
        };

        graph.addPass(std::move(probePass));

        auto occlusionPass = std::make_unique<graph::RenderGraphPass>();
        occlusionPass->name = "Ambient occlusion";
        occlusionPass->reads = {m_depth};
        occlusionPass->execute = [this](gpu::CommandList& commands) { renderAmbientOcclusion(commands); };
        graph.addPass(std::move(occlusionPass));

        auto scenePass = std::make_unique<graph::RenderGraphPass>();
        scenePass->name = "Scene";
        scenePass->reads = {m_shadows->getSunAtlas(), m_shadows->getLocalAtlas(), m_ambientOcclusion->getResult()};
        scenePass->execute = [this](gpu::CommandList& commands) { renderScene(commands); };
        graph.addPass(std::move(scenePass));
    }

    void SceneRenderer::addReflectionPass(graph::RenderGraph& graph, graph::TargetHandle motion)
    {
        m_reflections->setMotion(motion);

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Reflections";
        pass->reads = m_reflections->getReadTargets();
        pass->execute = [this](gpu::CommandList& commands)
        {
            const uint64_t data = m_surfaceReady ? m_reflections->render(commands, *m_camera, m_jitter, m_renderScene->getSun().direction) : 0;

            if(data == 0)
                return;

            if(m_debugView == DebugView::Lit)
                m_reflections->apply(commands, data, m_sky ? m_sky->getSkyData() : 0, m_probeData);
            else
                m_reflections->renderView(commands, data, m_debugView == DebugView::MirrorRays);
        };

        graph.addPass(std::move(pass));
    }

    void SceneRenderer::addObjectMotionPass(graph::RenderGraph& graph, graph::TargetHandle motion)
    {
        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Object motion";
        pass->execute = [this, motion](gpu::CommandList& commands) { renderObjectMotion(commands, motion); };
        graph.addPass(std::move(pass));
    }

    void SceneRenderer::setScene(Scene* scene)
    {
        m_scene = scene;
    }

    void SceneRenderer::setCamera(const Camera* camera)
    {
        m_camera = camera;
    }

    void SceneRenderer::setSky(SkyRenderer* sky)
    {
        m_sky = sky;
    }

    void SceneRenderer::setJitter(const math::Vec2& pixels)
    {
        m_jitter = pixels;
    }

    const math::Vec2& SceneRenderer::getJitter() const
    {
        return m_jitter;
    }

    void SceneRenderer::setTextureBias(float bias)
    {
        m_textureBias = bias;
    }

    float SceneRenderer::getTextureBias() const
    {
        return m_textureBias;
    }

    void SceneRenderer::setObjectMotion(bool enabled)
    {
        m_objectMotionEnabled = enabled;
    }

    bool SceneRenderer::isObjectMotion() const
    {
        return m_objectMotionEnabled;
    }

    void SceneRenderer::resetHistory()
    {
        m_reflections->resetHistory();
    }

    graph::TargetHandle SceneRenderer::getDepthTarget() const
    {
        return m_depth;
    }

    void SceneRenderer::gather(gpu::CommandList& commands)
    {
        m_gathered = false;
        m_occlusionReady = false;
        m_movedView.reset();
        m_stats = {};

        if(m_sky)
            m_sky->setProbeData(0);

        if(!m_scene || !m_camera)
            return;

        m_renderScene->gather(*m_scene, m_assets, m_emissiveStrength);
        m_probes->setLightProbes(m_renderScene->getLightProbes());

        std::span<const math::AABB> changes;

        if(m_probes->isActive() || m_shadows->hasDrawnTiles())
            changes = m_renderScene->findChanges();

        m_shadows->markChanged(changes);
        m_probes->update(*m_camera, changes);

        if(!m_renderScene->upload(commands))
            return;

        chooseLights(*m_camera);
        m_shadows->update(*m_camera, m_renderScene->getSun(), m_lights, m_visibleBounds.size(), m_probes->getSunShadowRadius());
        m_shadowData = m_shadows->writeData(commands);
        m_lightAddresses = writeLights(commands, *m_camera);

        m_stats.objects = static_cast<uint32_t>(m_renderScene->getObjects().size());
        m_gathered = m_shadowData != 0 && m_drawCounters->begin(commands);
        readDrawCounters();
    }

    void SceneRenderer::readDrawCounters()
    {
        const DrawCounters::Counts& camera = m_drawCounters->getCounts(DrawGroup::Camera);
        const DrawCounters::Counts& sun = m_drawCounters->getCounts(DrawGroup::SunShadows);
        const DrawCounters::Counts& local = m_drawCounters->getCounts(DrawGroup::LocalShadows);

        m_stats.visibleObjects = std::min(camera.objects, m_stats.objects);
        m_stats.shadowCasters = sun.objects;
        m_stats.localShadowCasters = local.objects;
        m_stats.cameraTriangles = camera.triangles;
        m_stats.sunShadowTriangles = sun.triangles + m_drawCounters->getCounts(DrawGroup::WideSunShadows).triangles;
        m_stats.localShadowTriangles = local.triangles;
        m_stats.probeTriangles = m_drawCounters->getCounts(DrawGroup::Probes).triangles;
    }

    math::Vec2 SceneRenderer::getScreenShift() const
    {
        const gpu::Extent2D extent = m_graph->getExtent(m_output);
        return {2.0f * m_jitter.x / static_cast<float>(std::max(extent.width, 1u)), 2.0f * m_jitter.y / static_cast<float>(std::max(extent.height, 1u))};
    }

    math::Mat4 SceneRenderer::getJitteredViewProjection(const Camera& camera) const
    {
        return math::translate(math::identity(), math::Vec3(getScreenShift(), 0.0f)) * camera.getProjectionMatrix() * camera.getViewMatrix();
    }

    void SceneRenderer::cull(gpu::CommandList& commands, const Camera& camera)
    {
        const float height = static_cast<float>(std::max(m_graph->getExtent(m_output).height, 1u));
        const bool orthographic = camera.getProjectionMode() == Camera::ProjectionMode::Orthographic;

        DetailLimit detail;
        detail.viewer = camera.getPosition();

        if(orthographic)
            detail.error = camera.getOrthographicSize() / height;
        else
            detail.errorPerMetre = 2.0f * std::tan(math::radians(camera.getFOV()) * 0.5f) / height;

        detail = detail.at(m_modelDetail);

        const math::Frustum frustum = math::makeFrustum(getJitteredViewProjection(camera));
        const math::Vec4 eye = orthographic ? math::Vec4(-camera.getForward(), 0.0f) : math::Vec4(camera.getPosition(), 1.0f);

        m_drawList->clear();
        m_cameraView = m_drawList->addView(frustum, detail, DrawFilter::Everything, m_drawCounters->getAddress(DrawGroup::Camera), eye);

        if(m_objectMotionEnabled && m_renderScene->hasMovedObjects())
            m_movedView = m_drawList->addView(frustum, detail, DrawFilter::MovedObjects, m_drawCounters->getAddress(DrawGroup::MovedObjects), eye);

        m_drawList->cull(commands, *m_renderScene);
    }

    void SceneRenderer::cullSunShadows(gpu::CommandList& commands, const Camera& camera)
    {
        if(camera.getProjectionMode() == Camera::ProjectionMode::Perspective)
            m_shadows->findReceivers(commands, camera, {m_graph->getTextureIndex(m_depth), m_graph->getExtent(m_depth), getScreenShift()}, m_shadowData);

        m_sunDrawList->clear();
        m_shadows->addSunViews(*m_sunDrawList, *m_drawCounters, m_renderScene->getSun().direction);
        m_sunDrawList->cull(commands, *m_renderScene);
    }

    bool SceneRenderer::usesAmbientOcclusion() const
    {
        const AmbientOcclusionSettings& settings = m_ambientOcclusion->getSettings();
        const bool visible = showsLighting(m_debugView) || m_debugView == DebugView::Occlusion;

        return settings.enabled && settings.strength > 0.0f && visible && m_camera && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
    }

    void SceneRenderer::renderDepth(gpu::CommandList& commands, const Camera& camera)
    {
        m_drawList->record(commands, *m_renderScene, m_cameraView, getJitteredViewProjection(camera), m_pipelines->depth);
    }

    void SceneRenderer::renderAmbientOcclusion(gpu::CommandList& commands)
    {
        if(!usesAmbientOcclusion())
        {
            m_ambientOcclusion->releaseTargets();
            return;
        }

        m_occlusionReady = m_gathered && m_ambientOcclusion->render(commands, *m_camera);
    }

    bool SceneRenderer::usesReflections() const
    {
        const bool applied = m_reflections->getSettings().enabled && m_debugView == DebugView::Lit;
        const bool visible = applied || m_debugView == DebugView::Reflections || m_debugView == DebugView::MirrorRays;

        return visible && m_camera && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
    }

    void SceneRenderer::renderScene(gpu::CommandList& commands)
    {
        m_surfaceReady = false;

        const bool savesSurface = usesReflections() && m_reflections->prepareTargets();

        if(!usesReflections())
            m_reflections->releaseTargets();

        const gpu::TextureHandle output = m_graph->getTexture(m_output);
        const gpu::DepthAttachment depth{m_graph->getTexture(m_depth), true, true};

        if(!output.valid() || !depth.texture.valid())
            return;

        std::vector<gpu::ColorAttachment> colors{{output, gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f}}};

        if(savesSurface)
            m_reflections->addSurfaceAttachments(colors);

        if(!commands.beginRendering(colors, depth))
            return;

        if(m_gathered)
            drawObjects(commands, *m_camera, savesSurface);

        commands.endRendering();
        m_surfaceReady = savesSurface;

        if(!m_gathered || !m_probes->getSettings().showProbes || !showsLighting(m_debugView))
            return;

        if(commands.beginRendering(output, std::nullopt, depth))
        {
            m_probes->drawProbes(commands, *m_camera, m_probeData);
            commands.endRendering();
        }
    }

    void SceneRenderer::drawObjects(gpu::CommandList& commands, const Camera& camera, bool savesSurface)
    {
        const uint64_t sceneData = writeSceneData(commands, camera);

        if(sceneData == 0)
            return;

        m_drawList->record(commands, *m_renderScene, m_cameraView, getJitteredViewProjection(camera), savesSurface ? m_pipelines->litWithSurface : m_pipelines->lit, sceneData);

        const ProbeRenderer::Stats& probes = m_probes->getStats();
        m_stats.probes = probes.probes;
        m_stats.readyProbes = probes.readyProbes;
        m_stats.probeLooks = probes.looks;
        m_stats.probeRestores = probes.restores;
        m_stats.cachedProbes = probes.cachedProbes;
        m_stats.probeMemoryBytes = probes.memoryBytes;
        m_stats.probeCacheBytes = probes.cacheBytes;

        const ShadowRenderer::Stats& shadows = m_shadows->getStats();
        m_stats.redrawnShadowTiles = shadows.redrawnTiles;
        m_stats.shadowedLights = shadows.shadowedLights;
        m_stats.shadowCastingLights = shadows.shadowCastingLights;
    }

    void SceneRenderer::renderObjectMotion(gpu::CommandList& commands, graph::TargetHandle motion)
    {
        if(!m_camera)
            return;

        m_objectMotion->setViewProjection(m_camera->getProjectionMatrix() * m_camera->getViewMatrix());

        if(!m_gathered || !m_movedView)
            return;

        const gpu::TextureHandle target = m_graph->getTexture(motion);
        const gpu::DepthAttachment depth{m_graph->getTexture(m_depth), true, true};

        if(!target.valid() || !depth.texture.valid() || !commands.beginRendering(target, std::nullopt, depth))
            return;

        m_objectMotion->draw(commands, *m_renderScene, *m_drawList, *m_movedView, getJitteredViewProjection(*m_camera));
        commands.endRendering();
    }

    void SceneRenderer::setAmbientIlluminance(const math::Vec3& illuminance)
    {
        m_ambientIlluminance = illuminance;
    }

    const math::Vec3& SceneRenderer::getAmbientIlluminance() const
    {
        return m_ambientIlluminance;
    }

    void SceneRenderer::setEmissiveStrength(float strength)
    {
        m_emissiveStrength = strength;
    }

    float SceneRenderer::getEmissiveStrength() const
    {
        return m_emissiveStrength;
    }

    void SceneRenderer::setDebugView(DebugView view)
    {
        m_debugView = view;
    }

    DebugView SceneRenderer::getDebugView() const
    {
        return m_debugView;
    }

    void SceneRenderer::setModelDetail(DetailLevel detail)
    {
        m_modelDetail = detail;
        m_probes->setModelDetail(detail);
    }

    DetailLevel SceneRenderer::getModelDetail() const
    {
        return m_modelDetail;
    }

    void SceneRenderer::setShadowSettings(const ShadowSettings& settings)
    {
        m_shadows->setSettings(settings);
    }

    const ShadowSettings& SceneRenderer::getShadowSettings() const
    {
        return m_shadows->getSettings();
    }

    void SceneRenderer::setProbeSettings(const ProbeSettings& settings)
    {
        m_probes->setSettings(settings);
    }

    const ProbeSettings& SceneRenderer::getProbeSettings() const
    {
        return m_probes->getSettings();
    }

    void SceneRenderer::setAmbientOcclusionSettings(const AmbientOcclusionSettings& settings)
    {
        m_ambientOcclusion->setSettings(settings);
    }

    const AmbientOcclusionSettings& SceneRenderer::getAmbientOcclusionSettings() const
    {
        return m_ambientOcclusion->getSettings();
    }

    void SceneRenderer::setReflectionSettings(const ReflectionSettings& settings)
    {
        m_reflections->setSettings(settings);
    }

    const ReflectionSettings& SceneRenderer::getReflectionSettings() const
    {
        return m_reflections->getSettings();
    }

    void SceneRenderer::setLightClustering(bool enabled)
    {
        m_lightClustering = enabled;
    }

    bool SceneRenderer::isLightClustering() const
    {
        return m_lightClustering;
    }

    void SceneRenderer::chooseLights(const Camera& camera)
    {
        m_lights.clear();
        m_visibleBounds.clear();
        m_probeLights.clear();

        const math::Frustum frustum = math::makeFrustum(camera.getProjectionMatrix() * camera.getViewMatrix());

        for(const RenderLight& light : m_renderScene->getLights())
        {
            if(light.range <= 0.0f || !isVisible(frustum, light.bounds))
                continue;

            m_lights.push_back(light);
            m_visibleBounds.push_back(light.bounds);
        }

        for(const RenderLight& light : m_renderScene->getLights())
        {
            if(light.range > 0.0f && !isVisible(frustum, light.bounds) && m_probes->isNear(light.bounds))
                m_lights.push_back(light);
        }

        for(uint32_t i = 0; i < m_lights.size(); ++i)
        {
            m_lights[i].nearProbes = m_probes->isNear(m_lights[i].bounds);

            if(m_lights[i].nearProbes)
                m_probeLights.push_back(i);
        }

        if(m_probeLights.size() > k_maxProbeLights)
        {
            const auto getDistance = [&](uint32_t index) { return math::length(m_lights[index].bounds.position - camera.getPosition()) - m_lights[index].bounds.radius; };

            std::nth_element(m_probeLights.begin(), m_probeLights.begin() + k_maxProbeLights, m_probeLights.end(), [&](uint32_t a, uint32_t b) { return getDistance(a) < getDistance(b); });
            m_probeLights.resize(k_maxProbeLights);
        }

        m_stats.lights = static_cast<uint32_t>(m_renderScene->getLights().size());
        m_stats.visibleLights = static_cast<uint32_t>(m_visibleBounds.size());
    }

    void SceneRenderer::fillLightData()
    {
        m_lightData.clear();

        for(size_t i = 0; i < m_lights.size(); ++i)
        {
            const RenderLight& light = m_lights[i];
            const ShadowRenderer::TileRange tiles = m_shadows->getTiles(i);

            LightGpuData& data = m_lightData.emplace_back();
            data.position = light.position;
            data.range = light.range;
            data.intensity = light.intensity;
            data.shadowTile = tiles.first;
            data.shadowTileCount = tiles.count;

            if(light.type == LightType::Spot)
            {
                const float cosOuter = std::cos(light.outerAngle);

                data.direction = light.direction;
                data.coneScale = 1.0f / std::max(std::cos(light.innerAngle) - cosOuter, 1e-4f);
                data.coneOffset = -cosOuter * data.coneScale;
            }
        }
    }

    SceneRenderer::LightAddresses SceneRenderer::writeLights(gpu::CommandList& commands, const Camera& camera)
    {
        static_assert(sizeof(LightGpuData) == 64, "LightGpuData must match the shader Light struct");

        const gpu::Extent2D extent = m_graph ? m_graph->getExtent(m_output) : gpu::Extent2D{};

        if(m_lights.empty() || extent.width == 0 || extent.height == 0)
            return {};

        fillLightData();

        if(m_lightClustering)
            m_lightClusters->build(camera, m_visibleBounds);
        else
            m_lightClusters->buildUnculled(camera, static_cast<uint32_t>(m_visibleBounds.size()));

        const auto upload = [&commands](const auto& items) -> uint64_t
        {
            const gpu::FrameMemory memory = commands.allocateFrameMemory(std::max(items.size_bytes(), size_t(16)), 16);

            if(!memory.valid())
                return 0;

            if(!items.empty())
                std::memcpy(memory.data, items.data(), items.size_bytes());

            return memory.deviceAddress;
        };

        const LightAddresses addresses{upload(std::span<const LightGpuData>(m_lightData)), upload(m_lightClusters->getClusters()), upload(m_lightClusters->getLightIndices()), upload(std::span<const uint32_t>(m_probeLights))};

        if(addresses.lights == 0 || addresses.clusters == 0 || addresses.indices == 0 || addresses.probeLights == 0)
            return {};

        return addresses;
    }

    uint64_t SceneRenderer::writeSceneData(gpu::CommandList& commands, const Camera& camera)
    {
        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(SceneGpuData), 16);

        m_probeData = m_probes->writeData(commands);

        if(m_sky)
            m_sky->setProbeData(m_probeData);

        if(!memory.valid() || m_probeData == 0)
            return 0;

        const RenderSun& sun = m_renderScene->getSun();

        SceneGpuData data;
        data.sunDirection = sun.direction;
        data.sunIlluminance = sun.illuminance;
        data.exposure = camera.getExposureScale();
        data.debugView = static_cast<uint32_t>(m_debugView);
        data.ambientIlluminance = m_ambientIlluminance;
        data.cameraPosition = camera.getPosition();
        data.cameraForward = camera.getForward();
        data.shadows = m_shadowData;
        data.probes = m_probeData;
        data.textureBias = m_textureBias;

        if(m_occlusionReady)
            data.occlusionTexture = m_graph->getTextureIndex(m_ambientOcclusion->getResult());

        if(m_sky && m_sky->getLighting().active)
        {
            const SkyLighting& lighting = m_sky->getLighting();

            data.sunIlluminance = sun.illuminance * lighting.sunTransmittance;
            data.skyScale = lighting.iblScale;
            data.iblTexture = lighting.iblTexture;
            data.cloudShadowOrigin = lighting.cloudShadowOrigin;
            data.cloudShadowScale = lighting.cloudShadowScale;
            data.cloudShadowTexture = lighting.cloudShadowTexture;
        }

        if(m_lightAddresses.lights != 0)
        {
            const gpu::Extent2D extent = m_graph->getExtent(m_output);

            data.lightCount = static_cast<uint32_t>(m_visibleBounds.size());
            data.clusterSliceScale = m_lightClusters->getSliceScale();
            data.clusterSliceBias = m_lightClusters->getSliceBias();
            data.clusterTileScale = {float(LightClusters::k_countX) / float(extent.width), float(LightClusters::k_countY) / float(extent.height)};
            data.lights = m_lightAddresses.lights;
            data.lightClusters = m_lightAddresses.clusters;
            data.lightIndices = m_lightAddresses.indices;
            data.probeLights = m_lightAddresses.probeLights;
            data.probeLightCount = static_cast<uint32_t>(m_probeLights.size());
        }

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    const SceneRenderer::Stats& SceneRenderer::getStats() const
    {
        return m_stats;
    }
} //namespace vlx::engine
