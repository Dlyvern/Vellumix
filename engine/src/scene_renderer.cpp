#include "engine/scene_renderer.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/far_world.hpp"
#include "engine/game_pack.hpp"
#include "engine/sky_renderer.hpp"

#include "ambient_occlusion.hpp"
#include "background_blur.hpp"
#include "background_picture.hpp"
#include "bounced_light.hpp"
#include "contact_shadows.hpp"
#include "decal_renderer.hpp"
#include "draw_counters.hpp"
#include "draw_list.hpp"
#include "fog_renderer.hpp"
#include "gpu_draw_list.hpp"
#include "light_clusters.hpp"
#include "look_pipelines.hpp"
#include "object_motion.hpp"
#include "plant_leans.hpp"
#include "probe_archive.hpp"
#include "probe_file.hpp"
#include "probe_renderer.hpp"
#include "program_pipelines.hpp"
#include "reflections.hpp"
#include "render_scene.hpp"
#include "scene_gpu_data.hpp"
#include "scene_surface.hpp"
#include "screen_motion.hpp"
#include "screen_rays.hpp"
#include "shadow_renderer.hpp"
#include "soft_light.hpp"
#include "soft_sun_shadows.hpp"
#include "texture_viewer.hpp"
#include "translucent_renderer.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/graph/render_graph_pass.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

namespace vlx::engine
{
    namespace
    {
        constexpr size_t k_maxProbeLights = 256;
        constexpr float k_prepassDepthBias = 2.0f;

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
        ProgramPipelines depth;
        ProgramPipelines lit;
        ProgramPipelines surface;
        ProgramPipelines surfaceWithSubsurface;
    };

    std::unique_ptr<SceneRenderer> SceneRenderer::create(gpu::Device& device, AssetStore& store, FileStreamer& streamer, core::ThreadPool& threadPool, gpu::Format colorFormat, gpu::Format depthFormat)
    {
        constexpr uint64_t k_tileDrawListBytes = 40 * 1024 * 1024;

        auto renderer = std::unique_ptr<SceneRenderer>(new SceneRenderer(device, store, streamer, threadPool));
        renderer->m_shadows = ShadowRenderer::create(device);
        renderer->m_probes = ProbeRenderer::create(device, threadPool, colorFormat, depthFormat);
        renderer->m_ambientOcclusion = AmbientOcclusion::create();
        renderer->m_screenRays = ScreenRays::create();
        renderer->m_contactShadows = ContactShadows::create();
        renderer->m_softSunShadows = SoftSunShadows::create();
        renderer->m_decals = DecalRenderer::create();
        renderer->m_softLight = SoftLight::create(colorFormat);
        renderer->m_bouncedLight = BouncedLight::create(colorFormat);
        renderer->m_reflections = Reflections::create(colorFormat);
        renderer->m_fog = FogRenderer::create(colorFormat);
        renderer->m_backgroundBlur = BackgroundBlur::create(colorFormat);
        renderer->m_backgroundPicture = BackgroundPicture::create(depthFormat);
        renderer->m_translucent = TranslucentRenderer::create(colorFormat, depthFormat);
        renderer->m_drawList = GpuDrawList::create(device);
        renderer->m_sunDrawList = GpuDrawList::create(device);
        renderer->m_tileDrawList = GpuDrawList::create(device, k_tileDrawListBytes);
        renderer->m_drawCounters = DrawCounters::create(device);
        renderer->m_plantLeans = PlantLeans::create(device);
        renderer->m_objectMotion = ObjectMotion::create(depthFormat);
        renderer->m_screenMotion = ScreenMotion::create();

        if(!renderer->m_shadows || !renderer->m_probes || !renderer->m_ambientOcclusion || !renderer->m_screenRays || !renderer->m_contactShadows || !renderer->m_softSunShadows || !renderer->m_decals || !renderer->m_softLight || !renderer->m_bouncedLight || !renderer->m_reflections || !renderer->m_fog || !renderer->m_backgroundBlur || !renderer->m_backgroundPicture || !renderer->m_translucent || !renderer->m_drawList || !renderer->m_sunDrawList || !renderer->m_tileDrawList || !renderer->m_drawCounters || !renderer->m_plantLeans || !renderer->m_objectMotion || !renderer->m_screenMotion)
            return nullptr;

        MeshPipelines lit;
        lit.opaque = makeMeshPipeline();
        lit.opaque.fragmentShader = gpu::loadShader("static_mesh.frag");
        lit.opaque.colorFormat = colorFormat;
        lit.opaque.depthFormat = depthFormat;

        lit.masked = lit.opaque;
        lit.masked.constants = {{k_alphaMaskConstant, 1}};

        lit.subsurface = lit.opaque;
        lit.subsurface.constants = {{k_subsurfaceConstant, 1}};

        lit.maskedSubsurface = lit.opaque;
        lit.maskedSubsurface.constants = {{k_alphaMaskConstant, 1}, {k_subsurfaceConstant, 1}};

        const auto makeSurfacePipelines = [&lit](const gpu::Shader& fragmentShader, bool withSubsurface)
        {
            MeshPipelines surface = lit;

            for(gpu::GraphicsPipelineDesc* pipeline : {&surface.opaque, &surface.masked, &surface.subsurface, &surface.maskedSubsurface})
            {
                pipeline->fragmentShader = fragmentShader;
                pipeline->extraColorFormats = SceneSurface::getFormats(withSubsurface);
            }

            return surface;
        };

        MeshPipelines surface = makeSurfacePipelines(gpu::loadShader("static_mesh_surface.frag"), false);
        MeshPipelines surfaceWithSubsurface = makeSurfacePipelines(gpu::loadShader("static_mesh_subsurface.frag"), true);

        MeshPipelines depth;
        depth.opaque = makeMeshPipeline();
        depth.opaque.depthFormat = depthFormat;
        depth.opaque.depthBiasConstant = k_prepassDepthBias;

        depth.masked = depth.opaque;
        depth.masked.fragmentShader = gpu::loadShader("shadow_masked.frag");

        if(lit.opaque.vertexShader.empty() || depth.masked.fragmentShader.empty())
            return nullptr;

        for(const MeshPipelines* set : {&lit, &surface, &surfaceWithSubsurface})
        {
            if(set->opaque.fragmentShader.empty())
                return nullptr;
        }

        for(MeshPipelines* set : {&depth, &lit, &surface, &surfaceWithSubsurface})
            set->addSwaying();

        for(MeshPipelines* set : {&lit, &surface, &surfaceWithSubsurface})
            set->addGround();

        ScenePipelines& pipelines = *renderer->m_pipelines;
        pipelines.depth = {std::move(depth), &SceneProgram::cutOut};
        pipelines.lit = {std::move(lit), &SceneProgram::lit};
        pipelines.surface = {std::move(surface), &SceneProgram::surface};
        pipelines.surfaceWithSubsurface = {std::move(surfaceWithSubsurface), &SceneProgram::surfaceWithSubsurface};

        LookPipelines& looks = *renderer->m_looks;

        for(const ProgramPipelines* set : {&pipelines.depth, &pipelines.lit, &pipelines.surface, &pipelines.surfaceWithSubsurface})
            looks.addSolid(*set);

        renderer->m_shadows->addPipelines(looks);
        renderer->m_probes->addPipelines(looks);
        renderer->m_objectMotion->addPipelines(looks);
        renderer->m_translucent->addPipelines(looks);
        renderer->m_decals->addPipelines(looks);

        return renderer;
    }

    SceneRenderer::SceneRenderer(gpu::Device& device, AssetStore& store, FileStreamer& streamer, core::ThreadPool& threadPool) : m_assets(store), m_probeArchive(std::make_unique<ProbeArchive>(streamer, threadPool)), m_surface(std::make_unique<SceneSurface>()), m_looks(std::make_unique<LookPipelines>(device, store.getPrograms())),
    m_renderScene(std::make_unique<RenderScene>(device, *m_looks)), m_pipelines(std::make_unique<ScenePipelines>()), m_lightClusters(std::make_unique<LightClusters>()), m_textureViewer(std::make_unique<TextureViewer>())
    {

    }

    SceneRenderer::~SceneRenderer() = default;

    void SceneRenderer::preparePipelines(gpu::Device& device)
    {
        m_shadows->preparePipelines(device);
        m_probes->preparePipelines(device);
        m_ambientOcclusion->preparePipelines(device);
        m_softLight->preparePipelines(device);
        m_screenRays->preparePipelines(device);
        m_contactShadows->preparePipelines(device);
        m_softSunShadows->preparePipelines(device);
        m_bouncedLight->preparePipelines(device);
        m_reflections->preparePipelines(device);
        m_fog->preparePipelines(device);
        m_backgroundBlur->preparePipelines(device);
        m_backgroundPicture->preparePipelines(device);
        m_plantLeans->preparePipelines(device);
        m_drawList->preparePipelines(device);
        m_screenMotion->preparePipelines(device);
    }

    void SceneRenderer::prepareUnusedLooks()
    {
        m_looks->prepareNormalLooks();
    }

    void SceneRenderer::prepareScene(Scene& scene)
    {
        m_renderScene->prepareLooks(scene, m_assets);

        if(m_farWorld)
            m_farWorld->getMeshes().each([this](PlacedId, const PlacedMesh& placed) { prepareMesh(placed.mesh); });
    }

    bool SceneRenderer::prepareMesh(MeshId mesh)
    {
        return m_renderScene->prepareMesh(mesh, m_scene, m_assets);
    }

    bool SceneRenderer::prepareMaterial(MaterialId material)
    {
        return m_renderScene->prepareMaterial(material, m_scene, m_assets);
    }

    bool SceneRenderer::prepareMaterial(const assets::MaterialFile& material, ProgramId program)
    {
        if(material.surface == assets::AlphaMode::Decal)
            return m_looks->prepare({.program = program, .decal = true});

        const SceneProgram* shader = m_assets.getPrograms().get(program);
        const bool isTranslucent = material.surface == assets::AlphaMode::Translucent;
        const bool hasSubsurface = material.subsurface > 0.0f || (shader && shader->hasSubsurface);

        MeshLook look{program, material.surface == assets::AlphaMode::Mask, hasSubsurface && !isTranslucent, false, isTranslucent};
        bool isReady = m_looks->prepare(look);

        if(m_renderScene->hasWind())
        {
            look.sways = true;
            isReady &= m_looks->prepare(look);
        }

        return isReady;
    }

    bool SceneRenderer::isPreparing() const
    {
        return m_looks->isWaiting();
    }

    void SceneRenderer::setWhenMissing(WhenMissing whenMissing)
    {
        m_looks->setWhenMissing(whenMissing);
    }

    WhenMissing SceneRenderer::getWhenMissing() const
    {
        return m_looks->getWhenMissing();
    }

    std::vector<std::string> SceneRenderer::takeMaterialsNotReady()
    {
        std::vector<std::string> names;

        for(const MaterialId id : m_looks->takeMaterialsNotReady())
        {
            const Material* material = m_assets.get(id);
            names.push_back(material ? material->name : "Default");
        }

        return names;
    }

    void SceneRenderer::addLightingPasses(graph::RenderGraph& graph, graph::TargetHandle output)
    {
        m_graph = &graph;
        m_output = output;

        m_shadows->createTargets(graph);
        m_probes->createTargets(graph);
        m_depth = graph.createTarget({"Scene depth", graph::RenderGraph::k_depthFormat, {}, output});
        m_ambientOcclusion->createTargets(graph, m_depth);
        m_surface->createTargets(graph, output);
        m_softLight->connect(graph, *m_surface, output);
        m_screenRays->createTargets(graph, output, m_depth, *m_surface);
        m_contactShadows->createTargets(graph, *m_screenRays);
        m_softSunShadows->createTargets(graph, *m_screenRays);
        m_decals->createTargets(graph, output, m_depth);
        m_bouncedLight->createTargets(graph, *m_screenRays);
        m_reflections->createTargets(graph, *m_screenRays);

        auto gatherPass = std::make_unique<graph::RenderGraphPass>();
        gatherPass->name = "Gather scene";
        gatherPass->execute = [this](gpu::CommandList& commands) { gather(commands); };
        graph.addPass(std::move(gatherPass));

        auto cullPass = std::make_unique<graph::RenderGraphPass>();
        cullPass->name = "Culling";
        cullPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered && !isPicturePaused())
                cull(commands, *m_camera);
        };

        graph.addPass(std::move(cullPass));

        auto depthPass = std::make_unique<graph::RenderGraphPass>();
        depthPass->name = "Scene depth";
        depthPass->depth = m_depth;
        depthPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered && !isPicturePaused())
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
        wideSunPass->execute = [this](gpu::CommandList& commands)
        {
            if(m_gathered)
                m_shadows->renderWideSun(commands, *m_renderScene, *m_sunDrawList);
        };

        graph.addPass(std::move(wideSunPass));

        auto probePass = std::make_unique<graph::RenderGraphPass>();
        probePass->name = "Light probes";
        probePass->reads = {m_shadows->getWideSunMaps().front(), m_shadows->getLocalAtlas()};
        probePass->execute = [this](gpu::CommandList& commands)
        {
            if(!m_gathered)
                return;

            fillProbes(commands);
            m_drawCounters->finish(commands);
        };

        graph.addPass(std::move(probePass));
    }

    void SceneRenderer::addPasses(graph::RenderGraph& graph)
    {
        const auto [wideSunMap, windySunMap] = m_shadows->getWideSunMaps();

        auto occlusionPass = std::make_unique<graph::RenderGraphPass>();
        occlusionPass->name = "Ambient occlusion";
        occlusionPass->reads = {m_depth};
        occlusionPass->execute = [this](gpu::CommandList& commands) { renderAmbientOcclusion(commands); };
        graph.addPass(std::move(occlusionPass));

        auto contactPass = std::make_unique<graph::RenderGraphPass>();
        contactPass->name = "Contact shadows";
        contactPass->reads = {m_shadows->getSunAtlas(), m_depth};
        contactPass->execute = [this](gpu::CommandList& commands) { renderContactShadows(commands); };
        graph.addPass(std::move(contactPass));

        auto softSunPass = std::make_unique<graph::RenderGraphPass>();
        softSunPass->name = "Soft sun shadows";
        softSunPass->reads = {m_shadows->getSunAtlas(), m_depth};
        softSunPass->execute = [this](gpu::CommandList& commands) { renderSoftSunShadows(commands); };
        graph.addPass(std::move(softSunPass));

        auto decalPass = std::make_unique<graph::RenderGraphPass>();
        decalPass->name = "Decals";
        decalPass->reads = {m_depth};
        decalPass->execute = [this](gpu::CommandList& commands) { renderDecals(commands); };
        graph.addPass(std::move(decalPass));

        auto scenePass = std::make_unique<graph::RenderGraphPass>();
        scenePass->name = "Scene";
        scenePass->reads = m_decals->getTargets();
        scenePass->reads.insert(scenePass->reads.end(), {m_shadows->getSunAtlas(), m_shadows->getLocalAtlas(), m_ambientOcclusion->getResult(), m_contactShadows->getResult(), m_softSunShadows->getResult()});
        scenePass->execute = [this](gpu::CommandList& commands) { renderScene(commands); };
        graph.addPass(std::move(scenePass));

        auto softLightPass = std::make_unique<graph::RenderGraphPass>();
        softLightPass->name = "Soft light";
        softLightPass->reads = m_surface->getReadTargets();
        softLightPass->reads.insert(softLightPass->reads.end(), {m_depth, m_ambientOcclusion->getResult()});
        softLightPass->execute = [this](gpu::CommandList& commands)
        {
            renderSoftLight(commands);
            renderProbeBalls(commands);
        };

        graph.addPass(std::move(softLightPass));

        m_fog->createTargets(graph, m_output, m_depth);

        auto fogCellsPass = std::make_unique<graph::RenderGraphPass>();
        fogCellsPass->name = "Fog cells";
        fogCellsPass->reads = {m_depth, wideSunMap, windySunMap, m_shadows->getLocalAtlas()};
        fogCellsPass->execute = [this](gpu::CommandList& commands) { fillFog(commands); };
        graph.addPass(std::move(fogCellsPass));
    }

    void SceneRenderer::addScreenRayPasses(graph::RenderGraph& graph, graph::TargetHandle motion)
    {
        m_screenRays->setMotion(motion);

        auto depthPass = std::make_unique<graph::RenderGraphPass>();
        depthPass->name = "Ray depth";
        depthPass->reads = m_screenRays->getReadTargets();
        depthPass->execute = [this](gpu::CommandList& commands) { startScreenRays(commands); };
        graph.addPass(std::move(depthPass));

        auto lightPass = std::make_unique<graph::RenderGraphPass>();
        lightPass->name = "Bounced light";
        lightPass->reads = {m_bouncedLight->getSoftLight(), m_ambientOcclusion->getResult()};
        lightPass->execute = [this](gpu::CommandList& commands) { renderBouncedLight(commands); };
        graph.addPass(std::move(lightPass));

        auto reflectionPass = std::make_unique<graph::RenderGraphPass>();
        reflectionPass->name = "Reflections";
        reflectionPass->reads = {m_reflections->getSoftReflection()};
        reflectionPass->execute = [this](gpu::CommandList& commands) { renderReflections(commands); };
        graph.addPass(std::move(reflectionPass));
    }

    void SceneRenderer::addFogPass(graph::RenderGraph& graph)
    {
        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Fog";
        pass->reads = {m_depth};
        pass->execute = [this](gpu::CommandList& commands) { m_fog->apply(commands); };
        graph.addPass(std::move(pass));
    }

    void SceneRenderer::addTranslucentPasses(graph::RenderGraph& graph, graph::TargetHandle motion)
    {
        m_backgroundBlur->createTargets(graph, m_output, m_depth);
        m_backgroundPicture->createTargets(graph, m_output, m_depth);
        m_screenMotion->createTargets(graph, m_depth, motion);

        auto blurPass = std::make_unique<graph::RenderGraphPass>();
        blurPass->name = "Background blur";
        blurPass->reads = {m_shadows->getSunAtlas(), m_shadows->getLocalAtlas()};
        blurPass->execute = [this](gpu::CommandList& commands) { blurBackground(commands); };
        graph.addPass(std::move(blurPass));

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Translucent";
        pass->reads = {m_shadows->getSunAtlas(), m_shadows->getLocalAtlas(), m_backgroundPicture->getNearestFaces(), m_backgroundPicture->getSurfaces()};
        pass->execute = [this](gpu::CommandList& commands) { renderTranslucent(commands, false); };
        graph.addPass(std::move(pass));

        auto motionPass = std::make_unique<graph::RenderGraphPass>();
        motionPass->name = "Translucent motion";
        motionPass->reads = {motion};
        motionPass->execute = [this](gpu::CommandList& commands) { renderTranslucentMotion(commands); };
        graph.addPass(std::move(motionPass));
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

    void SceneRenderer::setFarWorld(FarWorld* farWorld)
    {
        m_farWorld = farWorld;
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

    void SceneRenderer::setTextureStreaming(bool enabled)
    {
        m_streamsTextures = enabled;
    }

    const TextureNeeds& SceneRenderer::getTextureNeeds() const
    {
        return m_textureNeeds;
    }

    void SceneRenderer::setObjectMotion(bool enabled)
    {
        m_objectMotionEnabled = enabled;
    }

    bool SceneRenderer::isObjectMotion() const
    {
        return m_objectMotionEnabled;
    }

    void SceneRenderer::setTranslucentMotion(bool enabled)
    {
        m_translucentMotionEnabled = enabled;
    }

    const ScreenMotion& SceneRenderer::getScreenMotion() const
    {
        return *m_screenMotion;
    }

    void SceneRenderer::advance(float seconds)
    {
        m_looks->update();
        m_renderScene->advance(seconds);
        updateFarView();
    }

    void SceneRenderer::resetHistory()
    {
        m_bouncedLight->resetHistory();
        m_reflections->resetHistory();
        m_fog->resetHistory();
    }

    std::optional<SceneRenderer::MovingPlant> SceneRenderer::findMovingPlant(Entity entity) const
    {
        const std::optional<uint32_t> object = m_renderScene->findPlant(entity.getId());

        if(!object || m_renderScene->getWindAddress() == 0)
            return std::nullopt;

        return MovingPlant{m_renderScene->getObjectsAddress(), m_renderScene->getWindAddress(), *object, m_renderScene->getMovingBounds(*object)};
    }

    std::optional<SceneRenderer::DrawnObject> SceneRenderer::findDrawnObject(Entity entity) const
    {
        const std::optional<uint32_t> object = m_renderScene->findObject(entity.getId());

        if(!object || m_renderScene->getObjectsAddress() == 0 || m_renderScene->getMaterialsAddress() == 0)
            return std::nullopt;

        return DrawnObject{m_renderScene->getObjectsAddress(), m_renderScene->getMaterialsAddress(), m_renderScene->getBoxValuesAddress(), m_renderScene->getMaterialTime(), *object};
    }

    std::optional<uint32_t> SceneRenderer::findMaterialIndex(MaterialId material) const
    {
        return m_renderScene->findMaterialIndex(material);
    }

    graph::TargetHandle SceneRenderer::getDepthTarget() const
    {
        return m_depth;
    }

    void SceneRenderer::gather(gpu::CommandList& commands)
    {
        m_gathered = false;
        m_occlusionReady = false;
        m_contactShadowsReady = false;
        m_softSunReady = false;
        m_decalsReady = false;
        m_movedView.reset();
        m_translucent->clear();
        m_stats = {};

        if(m_sky)
            m_sky->setProbeData(0);

        if(!m_scene || !m_camera)
            return;

        m_looks->setLoading(std::exchange(m_wasLoading, m_sceneLoading) || m_sceneLoading);
        m_renderScene->gather(*m_scene, m_assets, m_farWorld ? &m_farWorld->getMeshes() : nullptr, m_emissiveStrength);

        const bool hasFarVersions = m_farWorld && m_farWorld->getMeshes().getCount() > 0;

        if(m_streamsTextures || hasFarVersions)
        {
            m_textureViewer->update(*m_camera, m_graph->getExtent(m_output), m_textureBias);
            m_renderScene->findTextureNeeds(*m_textureViewer, m_textureNeeds);
        }

        m_probes->setLightProbes(m_renderScene->getLightProbes());
        updateProbeLighting();

        RenderScene::Changes changes;

        if(m_probes->isActive() || m_shadows->keepsShadows())
            changes = m_renderScene->findChanges();

        m_shadows->markChanged(*m_renderScene, changes.objects);
        m_shadows->markChanged(*m_renderScene, changes.streamed);
        m_shadows->markChanged(*m_renderScene, changes.textures);
        updateProbes(changes.objects);

        m_viewer = *m_camera;
        m_viewer.setPosition(m_probes->getTourStop().value_or(m_camera->getPosition()));

        if(!m_renderScene->upload(commands, *m_plantLeans))
            return;

        RenderSun sun = m_renderScene->getSun();
        sun.castShadow = castsSunShadow();

        ShadowRenderer::WideSunNeed wideSun;
        wideSun.probeRadius = m_probes->getSunShadowRadius();
        wideSun.fogRadius = hasSunRays() && !isPicturePaused() ? FogRenderer::k_reach : 0.0f;
        wideSun.shadowsMove = (m_renderScene->hasWind() && m_renderScene->hasSwayingObjects()) || m_renderScene->hasMovingHoles();
        wideSun.isOnlySun = isPicturePaused();

        chooseLights(m_viewer);
        m_shadows->updatePrograms(*m_renderScene, m_assets.getPrograms());
        m_shadows->setSurfaceDetail(DetailLimit::ofPixel(m_viewer, m_graph->getExtent(m_output).height).at(m_modelDetail));
        m_shadows->update(m_viewer, sun, m_lights, m_visibleBounds.size(), wideSun);
        m_shadowData = m_shadows->writeData(commands);
        m_lightAddresses = writeLights(commands, m_viewer);

        m_stats.objects = m_renderScene->getObjectCount();
        m_gathered = m_shadowData != 0 && m_drawCounters->begin(commands);
        readDrawCounters();
    }

    void SceneRenderer::updateFarView()
    {
        if(!m_farWorld || !m_camera)
            return;

        const bool isSimpler = m_farDetail != DetailLevel::Full;
        const DetailLevel detail = isSimpler && m_modelDetail == DetailLevel::Full ? DetailLevel::High : m_modelDetail;
        const DetailLimit limit = DetailLimit::ofPixel(*m_camera, m_graph->getExtent(m_output).height).at(detail);
        const float factor = static_cast<float>(1u << static_cast<uint32_t>(m_farDetail));

        m_farWorld->setView({limit.viewer, limit.errorPerMetre * factor, limit.error * factor, m_camera->getFar()});

        if(std::exchange(m_hasNewDetail, false))
            m_farWorld->reloadTooFine();
    }

    bool SceneRenderer::isSceneUnfinished() const
    {
        return m_sceneLoading || m_shadersLoading || m_renderScene->isHoldingBack();
    }

    void SceneRenderer::updateProbes(std::span<const math::AABB> changes)
    {
        const bool wasWaiting = m_probeArchive->isWaiting();

        m_probeArchive->update(*m_probes, *m_renderScene, m_assets, isSceneUnfinished());
        m_probes->setWaiting(m_probeArchive->isWaiting());

        if(m_probes->isActive())
            m_probes->setSceneBounds(m_renderScene->findSceneBounds());

        m_probes->update(*m_camera, wasWaiting ? std::span<const math::AABB>() : changes);

        if(!m_probes->isActive())
            return;

        m_probes->setGaps(findGaps());

        if(!m_renderScene->hasAllCells())
            m_probes->stopSceneFill();
    }

    WorldGaps SceneRenderer::findGaps() const
    {
        const PresentCells* cells = m_renderScene->getPresentCells();

        if(!cells || m_renderScene->hasAllCells())
            return {};

        return WorldGaps::find(*cells, m_renderScene->getArrivedCells(), m_probes->getArea(), ProbeRenderer::k_viewDistance, [this](const CellPlace& place) { return m_farWorld && !m_farWorld->isMissing(place); });
    }

    void SceneRenderer::updateProbeLighting()
    {
        ProbeLighting lighting;
        lighting.sunDirection = m_renderScene->getSun().direction;
        lighting.sunIlluminance = getSunIlluminance();

        if(m_sky && m_sky->getLighting().active)
        {
            lighting.skyBrightness = m_sky->getLighting().iblScale;
            lighting.sky = m_renderScene->getSky();
        }

        m_probes->setLighting(lighting);
    }

    void SceneRenderer::fillProbes(gpu::CommandList& commands)
    {
        if(m_probes->isActive())
            m_probes->fill(commands, *m_renderScene, m_assets.getPrograms(), m_viewer, writeSceneData(commands, m_viewer), *m_tileDrawList, m_drawCounters->getAddress(DrawGroup::Probes));

        const ProbeRenderer::Stats& probes = m_probes->getStats();
        m_stats.probes = probes.probes;
        m_stats.readyProbes = probes.readyProbes;
        m_stats.probeLooks = probes.looks;
        m_stats.probeRestores = probes.restores;
        m_stats.cachedProbes = probes.cachedProbes;
        m_stats.savedProbes = probes.savedProbes;
        m_stats.probeMemoryBytes = probes.memoryBytes;
        m_stats.probeCacheBytes = probes.cacheBytes;
        m_stats.savedProbeBytes = probes.savedBytes;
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

    math::Vec3 SceneRenderer::getSunIlluminance() const
    {
        const math::Vec3& illuminance = m_renderScene->getSun().illuminance;
        return m_sky && m_sky->getLighting().active ? illuminance * m_sky->getLighting().sunTransmittance : illuminance;
    }

    bool SceneRenderer::castsSunShadow() const
    {
        return m_renderScene->getSun().castShadow && getSunIlluminance() != math::Vec3(0.0f);
    }

    bool SceneRenderer::hasSunRays() const
    {
        return usesFog() && castsSunShadow();
    }

    math::Vec2 SceneRenderer::getScreenShift() const
    {
        const gpu::Extent2D extent = m_graph->getExtent(m_output);
        return {2.0f * m_jitter.x / static_cast<float>(std::max(extent.width, 1u)), 2.0f * m_jitter.y / static_cast<float>(std::max(extent.height, 1u))};
    }

    math::Mat4 SceneRenderer::getJitteredProjection(const Camera& camera) const
    {
        return math::translate(math::identity(), math::Vec3(getScreenShift(), 0.0f)) * camera.getProjectionMatrix();
    }

    math::Mat4 SceneRenderer::getJitteredViewProjection(const Camera& camera) const
    {
        return getJitteredProjection(camera) * camera.getViewMatrix();
    }

    void SceneRenderer::cull(gpu::CommandList& commands, const Camera& camera)
    {
        const DetailLimit pixel = DetailLimit::ofPixel(camera, m_graph->getExtent(m_output).height);
        const DetailLimit detail = pixel.at(m_modelDetail);
        const bool orthographic = camera.getProjectionMode() == Camera::ProjectionMode::Orthographic;

        const math::Frustum frustum = math::makeFrustum(getJitteredViewProjection(camera));
        const math::Vec4 eye = orthographic ? math::Vec4(-camera.getForward(), 0.0f) : math::Vec4(camera.getPosition(), 1.0f);

        m_drawList->clear();
        m_cameraView = m_drawList->addView(frustum, detail, DrawFilter::SolidObjects, m_drawCounters->getAddress(DrawGroup::Camera), eye);

        if(m_objectMotionEnabled && (m_renderScene->hasMovedObjects() || m_renderScene->hasSwayingObjects()))
            m_movedView = m_drawList->addView(frustum, detail, DrawFilter::MovedObjects, m_drawCounters->getAddress(DrawGroup::MovedObjects), eye);

        m_drawList->cull(commands, *m_renderScene);

        m_translucent->choose(*m_renderScene, m_assets.getPrograms(), frustum, detail, pixel.errorPerMetre);
        m_stats.cameraTriangles += m_translucent->countTriangles();
    }

    void SceneRenderer::cullSunShadows(gpu::CommandList& commands, const Camera& camera)
    {
        if(camera.getProjectionMode() == Camera::ProjectionMode::Perspective && !isPicturePaused() && m_translucent->isEmpty())
            m_shadows->findReceivers(commands, camera, {m_graph->getTextureIndex(m_depth), m_graph->getExtent(m_depth), getScreenShift()}, m_shadowData);

        m_sunDrawList->clear();
        m_shadows->addSunViews(*m_sunDrawList, *m_drawCounters, *m_renderScene);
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
        m_pipelines->depth.update(m_renderScene->getBatches(), m_assets.getPrograms());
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

    bool SceneRenderer::usesContactShadows() const
    {
        const bool enabled = m_contactShadows->getSettings().enabled && m_shadows->getSettings().enabled && showsLighting(m_debugView);
        const bool visible = enabled || m_debugView == DebugView::ContactShadows;

        return visible && m_gathered && castsSunShadow() && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
    }

    void SceneRenderer::renderContactShadows(gpu::CommandList& commands)
    {
        if(!usesContactShadows())
        {
            m_contactShadows->releaseTargets();
            return;
        }

        m_contactShadowsReady = m_contactShadows->render(commands, *m_camera, m_jitter, m_renderScene->getSun().direction, m_shadowData);
    }

    void SceneRenderer::renderSoftSunShadows(gpu::CommandList& commands)
    {
        if(!m_gathered || !m_shadows->hasSoftSun() || !showsLighting(m_debugView))
        {
            m_softSunShadows->releaseTargets();
            return;
        }

        m_softSunReady = m_softSunShadows->render(commands, *m_camera, m_jitter, m_renderScene->getSun().direction, m_shadowData, m_shadows->getSettings().softSunQuality);
    }

    void SceneRenderer::renderDecals(gpu::CommandList& commands)
    {
        if(!m_gathered || isPicturePaused())
            return;

        if(m_renderScene->getDecals().empty())
        {
            m_decals->releaseTargets();
            return;
        }

        m_decalsReady = m_decals->render(commands, *m_renderScene, m_assets.getPrograms(), {m_camera, getJitteredProjection(*m_camera), m_textureBias});
    }

    bool SceneRenderer::usesReflections() const
    {
        const bool applied = m_reflections->getSettings().enabled && m_debugView == DebugView::Lit;
        const bool visible = applied || m_debugView == DebugView::Reflections || m_debugView == DebugView::MirrorRays;

        return visible && m_camera && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
    }

    bool SceneRenderer::usesBouncedLight() const
    {
        const bool visible = (m_bouncedLight->getSettings().enabled && m_debugView == DebugView::Lit) || m_debugView == DebugView::BouncedLight;

        return visible && m_camera && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
    }

    bool SceneRenderer::usesSoftLightPass() const
    {
        const bool visible = m_debugView == DebugView::Lit || m_debugView == DebugView::Reflections || m_debugView == DebugView::MirrorRays || m_debugView == DebugView::BouncedLight;

        return visible && m_camera && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
    }

    void SceneRenderer::prepareSurface()
    {
        m_savesSurface = usesSoftLightPass() && m_surface->prepareTargets(m_renderScene->hasSubsurface());
        m_savesSoftReflection = m_savesSurface && usesReflections() && m_reflections->prepareTargets();
        m_savesSoftLight = m_savesSurface && usesBouncedLight() && m_bouncedLight->prepareTargets();

        if(!usesSoftLightPass())
            m_surface->releaseTargets();

        if(!usesReflections())
            m_reflections->releaseTargets();

        if(!usesBouncedLight())
            m_bouncedLight->releaseTargets();

        if(usesReflections() || usesBouncedLight())
            m_screenRays->prepareTargets();
        else
            m_screenRays->releaseTargets();

        if(m_sky)
            m_sky->setHazeSaving(m_debugView == DebugView::Lit && (m_savesSoftReflection || m_savesSoftLight));
    }

    ProgramPipelines& SceneRenderer::getLitPipelines() const
    {
        if(!m_savesSurface)
            return m_pipelines->lit;

        return m_surface->hasSubsurface() ? m_pipelines->surfaceWithSubsurface : m_pipelines->surface;
    }

    void SceneRenderer::renderScene(gpu::CommandList& commands)
    {
        m_sceneData = 0;
        prepareSurface();

        const gpu::TextureHandle output = m_graph->getTexture(m_output);
        const gpu::DepthAttachment depth{m_graph->getTexture(m_depth), true, true};

        if(!output.valid() || !depth.texture.valid())
            return;

        std::vector<gpu::ColorAttachment> colors{{output, gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f}}};

        if(m_savesSurface)
            m_surface->addAttachments(colors);

        if(!commands.beginRendering(colors, depth))
            return;

        if(m_gathered)
            drawObjects(commands, *m_camera);

        commands.endRendering();
    }

    void SceneRenderer::renderSoftLight(gpu::CommandList& commands)
    {
        if(!m_savesSurface || m_sceneData == 0)
            return;

        SoftLight::View view;
        view.rays = ScreenRays::write(commands, m_screenRays->makeCameraData(*m_camera, m_jitter, m_renderScene->getSun().direction));
        view.scene = m_sceneData;

        if(m_savesSoftReflection)
            view.savedReflection = m_reflections->getSoftReflection();

        if(m_savesSoftLight)
            view.savedLight = m_bouncedLight->getSoftLight();

        m_softLight->render(commands, view);
    }

    void SceneRenderer::renderProbeBalls(gpu::CommandList& commands)
    {
        if(m_sceneData == 0 || !m_probes->getSettings().showProbes || !showsLighting(m_debugView))
            return;

        const gpu::DepthAttachment depth{m_graph->getTexture(m_depth), true, true};

        if(!commands.beginRendering(m_graph->getTexture(m_output), std::nullopt, depth))
            return;

        m_probes->drawProbes(commands, *m_camera, m_probeData);
        commands.endRendering();
    }

    void SceneRenderer::startScreenRays(gpu::CommandList& commands)
    {
        m_raysReady = m_sceneData != 0 && (m_savesSoftReflection || m_savesSoftLight) && m_screenRays->begin(commands, *m_camera, m_jitter, m_renderScene->getSun().direction);

        if(m_raysReady)
            return;

        m_bouncedLight->resetHistory();
        m_reflections->resetHistory();
    }

    void SceneRenderer::renderBouncedLight(gpu::CommandList& commands)
    {
        const uint64_t data = m_raysReady && m_savesSoftLight ? m_bouncedLight->render(commands, m_sceneData) : 0;

        if(data == 0)
            return;

        if(m_debugView != DebugView::Lit)
        {
            m_bouncedLight->renderView(commands, data);
            return;
        }

        const uint32_t haze = m_sky ? m_sky->getHazeTexture() : SkyLighting::k_noTexture;
        const uint32_t occlusion = m_occlusionReady ? m_graph->getTextureIndex(m_ambientOcclusion->getResult()) : k_noTexture;

        m_bouncedLight->apply(commands, data, haze, occlusion);
    }

    void SceneRenderer::renderReflections(gpu::CommandList& commands)
    {
        const uint64_t data = m_raysReady && m_savesSoftReflection ? m_reflections->render(commands, m_fog->getData()) : 0;

        if(data == 0)
            return;

        if(m_debugView == DebugView::Lit)
            m_reflections->apply(commands, data, m_sky ? m_sky->getHazeTexture() : SkyLighting::k_noTexture);
        else
            m_reflections->renderView(commands, data, m_debugView == DebugView::MirrorRays);
    }

    bool SceneRenderer::usesFog() const
    {
        const std::optional<components::Fog>& fog = m_renderScene->getFog();
        return fog && fog->density > 0.0f && m_debugView == DebugView::Lit && m_camera && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
    }

    bool SceneRenderer::hasLampsNearby(float distance) const
    {
        const auto isNearby = [&](const RenderLight& light)
        {
            return light.range > 0.0f && math::length(light.bounds.position - m_camera->getPosition()) < light.bounds.radius + distance;
        };

        return std::ranges::any_of(m_renderScene->getLights(), isNearby);
    }

    void SceneRenderer::fillFog(gpu::CommandList& commands)
    {
        constexpr float k_lampDistance = 2.0f * FogRenderer::k_reach;

        if(!m_gathered || m_sceneData == 0 || !usesFog())
        {
            m_fog->release();
            return;
        }

        FogRenderer::View view;
        view.viewProjection = getJitteredViewProjection(*m_camera);
        view.sceneData = m_sceneData;
        view.sunShadows = m_shadows->hasFogSun();
        view.lightProbes = m_probes->isActive();
        view.lamps = hasLampsNearby(k_lampDistance);

        m_fog->fill(commands, *m_renderScene->getFog(), view);
    }

    void SceneRenderer::drawObjects(gpu::CommandList& commands, const Camera& camera)
    {
        m_sceneData = writeSceneData(commands, camera);

        if(m_sceneData == 0)
            return;

        ProgramPipelines& pipelines = getLitPipelines();
        pipelines.update(m_renderScene->getBatches(), m_assets.getPrograms());

        m_drawList->record(commands, *m_renderScene, m_cameraView, getJitteredViewProjection(camera), pipelines, m_sceneData);

        const ShadowRenderer::Stats& shadows = m_shadows->getStats();
        m_stats.redrawnShadowTiles = shadows.redrawnTiles;
        m_stats.shadowedLights = shadows.shadowedLights;
        m_stats.shadowCastingLights = shadows.shadowCastingLights;
    }

    bool SceneRenderer::blursBackground() const
    {
        return m_sceneData != 0 && m_translucent->scatters() && m_debugView == DebugView::Lit && m_camera->getProjectionMode() == Camera::ProjectionMode::Perspective;
    }

    bool SceneRenderer::bendsBackground() const
    {
        return m_sceneData != 0 && m_translucent->bends() && m_debugView == DebugView::Lit;
    }

    void SceneRenderer::blurBackground(gpu::CommandList& commands)
    {
        if(!m_renderScene->hasTranslucent())
        {
            m_backgroundBlur->releaseTargets();
            m_backgroundPicture->releaseTargets();
            return;
        }

        if(!blursBackground())
            return;

        m_backgroundBlur->prepareTargets();

        if(!commands.beginRendering(m_graph->getTexture(m_backgroundBlur->getScatter()), gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f}, {m_graph->getTexture(m_depth), true, true}))
            return;

        m_translucent->drawScatter(commands, *m_renderScene, getJitteredViewProjection(*m_camera), m_sceneData);
        commands.endRendering();
        commands.transition(m_graph->getTexture(m_backgroundBlur->getScatter()), gpu::TextureState::Sampled);

        renderTranslucent(commands, true);
        m_backgroundBlur->render(commands, *m_camera);
    }

    bool SceneRenderer::reflectsOnTranslucent() const
    {
        return m_raysReady && m_savesSoftReflection && m_debugView == DebugView::Lit;
    }

    uint64_t SceneRenderer::writeTranslucentRays(gpu::CommandList& commands) const
    {
        ScreenRays::Data rays = m_screenRays->makeData(1, 1, false);
        rays.maxRoughness = m_reflections->getSettings().roughnessLimit;
        rays.depthTexture = m_backgroundPicture->getSurfacesIndex();
        rays.colorTexture = m_backgroundPicture->getPictureIndex();
        return ScreenRays::write(commands, rays);
    }

    void SceneRenderer::renderTranslucent(gpu::CommandList& commands, bool behindScatter)
    {
        if(m_sceneData == 0 || m_translucent->isEmpty() || !showsMeshes(m_debugView))
            return;

        TranslucentRenderer::View view{m_renderScene.get(), getJitteredViewProjection(*m_camera), 0, m_graph->getTexture(m_output), m_graph->getTexture(m_depth)};

        if(blursBackground())
            view.scatterTexture = m_graph->getTextureIndex(m_backgroundBlur->getScatter());

        const bool bends = bendsBackground();
        const bool reflects = reflectsOnTranslucent();

        if((bends || reflects) && m_backgroundPicture->start(commands, m_camera->getProjectionMatrix(), bends))
            view.background = m_backgroundPicture.get();

        SceneGpuData data = makeSceneData(*m_camera);
        data.fog = m_fog->getData();
        data.sky = m_sky ? m_sky->getHazeData() : 0;

        if(reflects && view.background && view.background->update(commands))
            data.rays = writeTranslucentRays(commands);

        view.sceneData = writeSceneData(commands, data);

        if(view.sceneData == 0)
            return;

        if(m_debugView != DebugView::Lit)
            m_translucent->drawSolid(commands, view);
        else if(behindScatter)
            m_translucent->drawBehindScatter(commands, view);
        else
            m_translucent->draw(commands, view);
    }

    void SceneRenderer::renderTranslucentMotion(gpu::CommandList& commands)
    {
        m_screenMotion->showSolidOnly();

        if(!m_translucentMotionEnabled || !m_renderScene->hasTranslucent())
        {
            m_screenMotion->releaseTargets();
            return;
        }

        if(m_sceneData == 0 || m_translucent->isEmpty() || !m_screenMotion->copySolid(commands))
            return;

        SceneGpuData data = makeSceneData(*m_camera);
        data.motion = m_objectMotion->writeData(commands, *m_renderScene);

        TranslucentRenderer::View view{m_renderScene.get(), getJitteredViewProjection(*m_camera), writeSceneData(commands, data), m_graph->getTexture(m_output), m_graph->getTexture(m_depth)};

        if(data.motion == 0 || view.sceneData == 0)
            return;

        if(bendsBackground() && m_backgroundPicture->start(commands, m_camera->getProjectionMatrix(), true))
            view.background = m_backgroundPicture.get();

        m_translucent->drawMotion(commands, view, *m_screenMotion);
        m_screenMotion->showTranslucent(commands);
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

        m_objectMotion->draw(commands, *m_renderScene, m_assets.getPrograms(), *m_drawList, *m_movedView, getJitteredViewProjection(*m_camera));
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
        m_hasNewDetail |= m_modelDetail != detail;
        m_modelDetail = detail;
    }

    DetailLevel SceneRenderer::getModelDetail() const
    {
        return m_modelDetail;
    }

    void SceneRenderer::setFarDetail(DetailLevel detail)
    {
        m_hasNewDetail |= m_farDetail != detail;
        m_farDetail = detail;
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

    void SceneRenderer::setSceneLoading(bool loading)
    {
        m_sceneLoading = loading;
    }

    void SceneRenderer::setShadersLoading(bool loading)
    {
        m_shadersLoading = loading;
    }

    void SceneRenderer::openProbeFile(const std::filesystem::path& cacheDirectory, assets::AssetId scene)
    {
        m_probeArchive->open(ProbeFile(cacheDirectory, scene), *m_probes);
    }

    void SceneRenderer::openProbeFile(const GamePack& pack, assets::AssetId scene)
    {
        m_probeArchive->open(ProbeFile(pack.getFile(), scene), *m_probes);
    }

    void SceneRenderer::closeProbeFile()
    {
        m_probeArchive->close(*m_probes);
    }

    void SceneRenderer::saveProbeFile(const std::filesystem::path& cacheDirectory, assets::AssetId scene)
    {
        if(m_scene)
            m_renderScene->updateCells(*m_scene);

        if(!m_sceneLoading && !m_renderScene->isHoldingBack())
            m_probeArchive->save(ProbeFile(cacheDirectory, scene), *m_probes, *m_renderScene, m_assets);
    }

    bool SceneRenderer::canFillProbes() const
    {
        return m_probes->isActive() && m_camera && !isSceneUnfinished() && !m_probeArchive->isWaiting() && m_renderScene->hasAllCells();
    }

    void SceneRenderer::startProbeFill()
    {
        if(canFillProbes())
            m_probes->startSceneFill(m_camera->getPosition(), m_renderScene->makeLook(m_assets).flatten());
    }

    void SceneRenderer::stopProbeFill()
    {
        m_probes->stopSceneFill();
    }

    const ProbeFillStatus& SceneRenderer::getProbeFillStatus() const
    {
        return m_probes->getFillStatus();
    }

    bool SceneRenderer::isPicturePaused() const
    {
        return m_probes->isTouring();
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

    void SceneRenderer::setBouncedLightSettings(const BouncedLightSettings& settings)
    {
        m_bouncedLight->setSettings(settings);
    }

    const BouncedLightSettings& SceneRenderer::getBouncedLightSettings() const
    {
        return m_bouncedLight->getSettings();
    }

    void SceneRenderer::setContactShadowSettings(const ContactShadowSettings& settings)
    {
        m_contactShadows->setSettings(settings);
    }

    const ContactShadowSettings& SceneRenderer::getContactShadowSettings() const
    {
        return m_contactShadows->getSettings();
    }

    void SceneRenderer::setFogSettings(const FogSettings& settings)
    {
        m_fog->setSettings(settings);
    }

    const FogSettings& SceneRenderer::getFogSettings() const
    {
        return m_fog->getSettings();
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
        const auto isShown = [&](const RenderLight& light) { return !isPicturePaused() && isVisible(frustum, light.bounds); };

        for(const RenderLight& light : m_renderScene->getLights())
        {
            if(light.range <= 0.0f || !isShown(light))
                continue;

            m_lights.push_back(light);
            m_visibleBounds.push_back(light.bounds);
        }

        for(const RenderLight& light : m_renderScene->getLights())
        {
            if(light.range > 0.0f && !isShown(light) && m_probes->isNear(light.bounds))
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
        m_probeData = m_probes->writeData(commands);

        if(m_sky)
            m_sky->setProbeData(m_probeData);

        if(m_probeData == 0)
            return 0;

        SceneGpuData data = makeSceneData(camera);

        if(m_occlusionReady)
            data.occlusionTexture = m_graph->getTextureIndex(m_ambientOcclusion->getResult());

        if(m_contactShadowsReady)
            data.contactShadowTexture = m_graph->getTextureIndex(m_contactShadows->getResult());

        if(m_softSunReady)
            data.softSunTexture = m_graph->getTextureIndex(m_softSunShadows->getResult());

        if(m_decalsReady)
        {
            data.decalColorTexture = m_decals->getColorTexture();
            data.decalSlopeTexture = m_decals->getSlopeTexture();
            data.decalRoughnessTexture = m_decals->getRoughnessTexture();
            data.decalGlowTexture = m_decals->getGlowTexture();
        }

        return writeSceneData(commands, data);
    }

    uint64_t SceneRenderer::writeSceneData(gpu::CommandList& commands, const SceneGpuData& data)
    {
        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(data), 16);

        if(!memory.valid())
            return 0;

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    SceneGpuData SceneRenderer::makeSceneData(const Camera& camera) const
    {
        SceneGpuData data;
        data.sunDirection = m_renderScene->getSun().direction;
        data.sunIlluminance = getSunIlluminance();
        data.exposure = camera.getExposureScale();
        data.debugView = static_cast<uint32_t>(m_debugView);
        data.ambientIlluminance = m_ambientIlluminance;
        data.cameraPosition = camera.getPosition();
        data.cameraForward = camera.getForward();
        data.shadows = m_shadowData;
        data.probes = m_probeData;
        data.textureBias = m_textureBias;
        data.boxValues = m_renderScene->getBoxValuesAddress();
        data.materialTime = m_renderScene->getMaterialTime();
        data.ground = m_renderScene->getGround();

        if(m_sky && m_sky->getLighting().active)
        {
            const SkyLighting& lighting = m_sky->getLighting();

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

        return data;
    }

    const SceneRenderer::Stats& SceneRenderer::getStats() const
    {
        return m_stats;
    }
} //namespace vlx::engine
