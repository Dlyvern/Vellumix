#include "probe_renderer.hpp"

#include "draw_list.hpp"
#include "probe_faces.hpp"
#include "probe_storage.hpp"
#include "scene_gpu_data.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/gpu/stats.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <map>
#include <string_view>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_lookColumns = 8;
        constexpr uint32_t k_relightColumns = 32;
        constexpr uint32_t k_lightColumns = 32;
        constexpr uint32_t k_irradianceTile = 10;
        constexpr uint32_t k_distanceTile = 18;
        constexpr uint32_t k_reflectionTile = 18;

        constexpr int32_t k_minProbesPerAxis = 2;
        constexpr int32_t k_maxProbesAcross = 64;
        constexpr int32_t k_maxProbesUp = 32;
        constexpr int32_t k_maxProbes = 16384;
        constexpr uint32_t k_maxLooks = 64;
        constexpr uint32_t k_maxRelights = 4096;
        constexpr uint32_t k_maxRestores = 256;
        constexpr uint32_t k_maxLightSaves = 128;
        constexpr uint32_t k_maxTourLightSaves = 1024;
        constexpr uint32_t k_tourRelightRounds = 20;
        constexpr uint32_t k_maxCacheMegabytes = 16384;
        constexpr uint64_t k_megabyte = 1024 * 1024;

        constexpr float k_changeReach = 4.0f;
        constexpr size_t k_maxChanges = 64;

        constexpr float k_nearPlane = 0.02f;
        constexpr float k_missDistance = 60000.0f;
        constexpr float k_distanceReach = 1.5f * 1.7320508f;
        constexpr float k_ballRadius = 0.1f;
        constexpr uint64_t k_reservedFrameMemory = 3 * 1024 * 1024;
        constexpr uint64_t k_maxLookCost = 40'000'000;
        constexpr uint64_t k_trianglesPerItem = 300;
        constexpr std::string_view k_lookZone = "Probe looks";
        constexpr double k_leastLookBudgetMs = 8.0;
        constexpr double k_lookBudgetShare = 1.0 / 3.0;
        constexpr double k_fillLookBudgetMs = 30.0;
        constexpr double k_newMeasurementWeight = 0.1;
        constexpr float k_sunShadowMargin = 48.0f;
        constexpr float k_lightMargin = 16.0f;

        constexpr gpu::Format k_radianceFormat = gpu::Format::RGBA16Sfloat;
        constexpr gpu::Format k_distanceFormat = gpu::Format::RG16Sfloat;
        constexpr gpu::Format k_irradianceFormat = gpu::Format::RGBA16Sfloat;
        constexpr gpu::Format k_skyVisibilityFormat = gpu::Format::R8Unorm;
        constexpr gpu::Format k_savedLightFormat = gpu::Format::R32Uint;

        static_assert(k_radianceFormat == k_irradianceFormat, "One pipeline restores the soft light and the reflections");

        const std::array<gpu::Format, 4> k_surfaceFormats
        {
            gpu::Format::RGBA8Srgb, gpu::Format::RG8Unorm, gpu::Format::R16Sfloat, gpu::Format::RG11B10Ufloat
        };

        constexpr uint32_t k_distanceSurface = 2;
        constexpr uint64_t k_surfaceBytes = 4 + 2 + 2 + 4;

        constexpr float k_placeOffsetRange = 0.5f;

        struct PlaceGpuData
        {
            int16_t offset[3]{};
            uint16_t fade{0};
        };

        static_assert(sizeof(PlaceGpuData) == 8, "PlaceGpuData must match the shader ProbePlaces block");

        PlaceGpuData makePlace(const math::Vec3& offsetInCells, float fade)
        {
            PlaceGpuData place;

            for(int axis = 0; axis < 3; ++axis)
                place.offset[axis] = static_cast<int16_t>(std::clamp(offsetInCells[axis] / k_placeOffsetRange, -1.0f, 1.0f) * 32767.0f);

            place.fade = static_cast<uint16_t>(std::ceil(fade * 65535.0f));
            return place;
        }

        struct BallPush
        {
            math::Mat4 viewProjection;
            uint64_t probes{0};
            float exposure{1.0f};
            float radius{0.0f};
            math::Vec3 right{1.0f, 0.0f, 0.0f};
            float padding{0.0f};
            math::Vec3 up{0.0f, 1.0f, 0.0f};
        };

        static_assert(offsetof(BallPush, right) == 80 && offsetof(BallPush, up) == 96, "BallPush must match the shader push block");

        components::LightProbes sanitize(const components::LightProbes& lightProbes)
        {
            components::LightProbes result;
            result.spacing = std::clamp(lightProbes.spacing, 0.25f, 8.0f);
            result.detail = lightProbes.detail <= 8 ? 8 : lightProbes.detail <= 16 ? 16 : 32;
            result.bounceStrength = std::clamp(lightProbes.bounceStrength, 0.0f, 4.0f);
            result.glowStrength = std::clamp(lightProbes.glowStrength, 0.0f, 4.0f);
            result.leakProtection = std::clamp(lightProbes.leakProtection, 0.0f, 1.0f);
            result.reactionSpeed = std::clamp(lightProbes.reactionSpeed, 0.1f, 60.0f);

            return result;
        }

        math::IVec3 getProbeCount(const ProbeSettings& settings, float spacing)
        {
            const auto across = static_cast<int32_t>(std::lround(settings.areaWidth / spacing));
            const auto up = static_cast<int32_t>(std::lround(settings.areaHeight / spacing));

            math::IVec3 count;
            count.x = std::clamp(across, k_minProbesPerAxis, k_maxProbesAcross);
            count.y = std::clamp(up, k_minProbesPerAxis, k_maxProbesUp);

            while(count.x * count.x * count.y > k_maxProbes)
                --count.x;

            count.z = count.x;
            return count;
        }

        uint32_t divideUp(uint32_t value, uint32_t divisor)
        {
            return (value + divisor - 1) / divisor;
        }

        math::Vec2 getTexel(gpu::Extent2D extent)
        {
            return {1.0f / static_cast<float>(extent.width), 1.0f / static_cast<float>(extent.height)};
        }

        uint64_t getTexels(gpu::Extent2D extent)
        {
            return static_cast<uint64_t>(extent.width) * extent.height;
        }
    } //namespace

    ProbeRenderer::ProbeRenderer(gpu::Device& device, core::ThreadPool& threadPool) : m_threadPool(threadPool), m_readback(device), m_lightReadback(device)
    {
        m_cache.setLimit(m_settings.cacheMegabytes * k_megabyte);
    }

    std::unique_ptr<ProbeRenderer> ProbeRenderer::create(gpu::Device& device, core::ThreadPool& threadPool, gpu::Format colorFormat, gpu::Format depthFormat)
    {
        static_assert(offsetof(FillPush, sources) == 40 && offsetof(FillPush, scene) == 64 && offsetof(FillPush, manyBounces) == 80, "FillPush must match the shader push block");
        static_assert(offsetof(TileGpuData, slot) == 16 && offsetof(TileGpuData, pictures) == 24 && offsetof(TileGpuData, hasGlow) == 32 && offsetof(TileGpuData, light) == 40 && sizeof(TileGpuData) == 48, "TileGpuData must match the shader ProbeTile struct");

        auto renderer = std::unique_ptr<ProbeRenderer>(new ProbeRenderer(device, threadPool));

        gpu::GraphicsPipelineDesc look = makeMeshPipeline();
        look.fragmentShader = gpu::loadShader("probe_look.frag");
        look.colorFormat = k_surfaceFormats[0];
        look.extraColorFormats = {k_surfaceFormats[1], k_surfaceFormats[2], k_surfaceFormats[3]};
        look.depthFormat = graph::RenderGraph::k_depthFormat;
        look.cullMode = gpu::CullMode::None;

        MeshPipelines lookPipelines;
        lookPipelines.opaque = look;
        lookPipelines.masked = look;
        lookPipelines.masked.constants = {{k_alphaMaskConstant, 1}};
        lookPipelines.addGround();
        renderer->m_lookPipelines = {std::move(lookPipelines), &SceneProgram::probeLook};

        const gpu::Shader tileShader = gpu::loadShader("probe_tile.vert");
        bool loaded = !look.vertexShader.empty() && !look.fragmentShader.empty() && !tileShader.empty();

        const auto makeTilePipeline = [&](const char* fragmentShader, gpu::Format format, std::vector<gpu::Format> extraFormats = {})
        {
            gpu::GraphicsPipelineDesc pipeline;
            pipeline.vertexShader = tileShader;
            pipeline.fragmentShader = gpu::loadShader(fragmentShader);
            pipeline.colorFormat = format;
            pipeline.extraColorFormats = std::move(extraFormats);
            pipeline.depthTest = false;
            pipeline.depthWrite = false;

            loaded = loaded && !pipeline.fragmentShader.empty();
            return pipeline;
        };

        renderer->m_storePipeline = makeTilePipeline("probe_store.frag", look.colorFormat, look.extraColorFormats);
        renderer->m_restorePipeline = makeTilePipeline("probe_restore.frag", look.colorFormat, look.extraColorFormats);
        renderer->m_restoreLightPipeline = makeTilePipeline("probe_restore_light.frag", k_irradianceFormat, {k_skyVisibilityFormat});
        renderer->m_saveLightPipeline = makeTilePipeline("probe_save_light.frag", k_savedLightFormat);
        renderer->m_distancePipeline = makeTilePipeline("probe_distance.frag", k_distanceFormat);
        renderer->m_relightPipeline = makeTilePipeline("probe_relight.frag", k_radianceFormat);
        renderer->m_irradiancePipeline = makeTilePipeline("probe_irradiance.frag", k_irradianceFormat, {k_skyVisibilityFormat});
        renderer->m_irradiancePipeline.blendMode = gpu::BlendMode::Alpha;
        renderer->m_reflectionPipeline = makeTilePipeline("probe_reflection.frag", k_radianceFormat, {k_skyVisibilityFormat});
        renderer->m_reflectionPipeline.blendMode = gpu::BlendMode::Alpha;

        gpu::GraphicsPipelineDesc& ball = renderer->m_ballPipeline;
        ball.vertexShader = gpu::loadShader("probe_ball.vert");
        ball.fragmentShader = gpu::loadShader("probe_ball.frag");
        ball.colorFormat = colorFormat;
        ball.depthFormat = depthFormat;

        if(!loaded || ball.vertexShader.empty() || ball.fragmentShader.empty())
            return nullptr;

        return renderer;
    }

    void ProbeRenderer::preparePipelines(gpu::Device& device) const
    {
        for(const gpu::GraphicsPipelineDesc* pipeline : {&m_storePipeline, &m_restorePipeline, &m_restoreLightPipeline, &m_saveLightPipeline, &m_distancePipeline, &m_relightPipeline, &m_irradiancePipeline, &m_reflectionPipeline, &m_ballPipeline})
            device.preparePipeline(*pipeline);
    }

    void ProbeRenderer::addPipelines(LookPipelines& looks) const
    {
        looks.addSolid(m_lookPipelines);
    }

    void ProbeRenderer::createTargets(graph::RenderGraph& graph)
    {
        m_graph = &graph;

        constexpr gpu::Extent2D k_unused{1, 1};

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
        {
            m_lookTargets[i] = graph.createTarget({"Probe look", k_surfaceFormats[i], k_unused});
            m_surfaces[i] = graph.createTarget({"Probe surfaces", k_surfaceFormats[i], k_unused});
        }

        m_lookDepth = graph.createTarget({"Probe look depth", graph::RenderGraph::k_depthFormat, k_unused});
        m_radiance = graph.createTarget({"Probe radiance", k_radianceFormat, k_unused});
        m_distance = graph.createTarget({"Probe distance", k_distanceFormat, k_unused});
        m_irradiance = graph.createTarget({"Probe irradiance", k_irradianceFormat, k_unused});
        m_skyVisibility = graph.createTarget({"Probe sky visibility", k_skyVisibilityFormat, k_unused});
        m_reflection = graph.createTarget({"Probe reflection", k_radianceFormat, k_unused});
        m_reflectionSky = graph.createTarget({"Probe reflection sky", k_skyVisibilityFormat, k_unused});
        m_savedLight = graph.createTarget({"Probe saved light", k_savedLightFormat, k_unused});

        resizeTargets();
    }

    void ProbeRenderer::setSettings(const ProbeSettings& settings)
    {
        m_wantedSettings = settings;
        m_wantedSettings.areaWidth = std::clamp(settings.areaWidth, 2.0f, 512.0f);
        m_wantedSettings.areaHeight = std::clamp(settings.areaHeight, 2.0f, 256.0f);
        m_wantedSettings.looksPerFrame = std::clamp(settings.looksPerFrame, 1u, k_maxLooks);
        m_wantedSettings.relightsPerFrame = std::clamp(settings.relightsPerFrame, 1u, k_maxRelights);
        m_wantedSettings.cacheMegabytes = std::min(settings.cacheMegabytes, k_maxCacheMegabytes);
    }

    const ProbeSettings& ProbeRenderer::getSettings() const
    {
        return m_wantedSettings;
    }

    void ProbeRenderer::setLightProbes(const std::optional<components::LightProbes>& lightProbes)
    {
        const bool active = m_wantedSettings.enabled && lightProbes.has_value();
        const components::LightProbes wanted = lightProbes ? sanitize(*lightProbes) : m_lightProbes;

        if(active == m_active && wanted == m_lightProbes && m_wantedSettings == m_settings)
            return;

        const bool newPictures = active != m_active || wanted.spacing != m_lightProbes.spacing || wanted.detail != m_lightProbes.detail || m_wantedSettings.detail != m_settings.detail;
        const bool newArea = m_wantedSettings.areaWidth != m_settings.areaWidth || m_wantedSettings.areaHeight != m_settings.areaHeight || m_wantedSettings.coarseGrid != m_settings.coarseGrid;

        m_active = active;
        m_lightProbes = wanted;
        m_settings = m_wantedSettings;
        m_cache.setLimit(m_settings.cacheMegabytes * k_megabyte);

        if(newPictures)
            forgetPictures();
        else if(newArea)
            resetGrids();

        if(m_graph)
            resizeTargets();
    }

    void ProbeRenderer::resetGrids()
    {
        m_filled = false;
        m_hasLight = false;
        m_sceneFill.stop();
        m_tour.stop();
        m_fillStatus = {};
        m_fillResult.reset();

        if(m_active)
            m_grids.reset(getProbeCount(m_settings, m_lightProbes.spacing), m_lightProbes.spacing, m_settings.coarseGrid);
        else
            m_grids.clear();
    }

    bool ProbeRenderer::isActive() const
    {
        return m_active;
    }

    void ProbeRenderer::setLighting(const ProbeLighting& lighting)
    {
        m_lighting = lighting;
        m_lighting.bounceStrength = m_lightProbes.bounceStrength;
        m_lighting.glowStrength = m_lightProbes.glowStrength;

        if(m_steadyLighting.isSimilar(m_lighting))
            return;

        m_steadyLighting = m_lighting;
        m_lightingTime = getTime();
    }

    const ProbeLighting& ProbeRenderer::getLighting() const
    {
        return m_lighting;
    }

    void ProbeRenderer::setSceneBounds(const std::optional<math::AABB>& bounds)
    {
        m_grids.setSceneBounds(bounds);
    }

    void ProbeRenderer::setWaiting(bool waiting)
    {
        m_waiting = waiting;
    }

    void ProbeRenderer::setGaps(WorldGaps gaps)
    {
        if(m_gaps == gaps)
            return;

        m_gaps = std::move(gaps);
        m_grids.finishIncomplete(m_gaps);
    }

    math::AABB ProbeRenderer::getArea() const
    {
        return m_grids.getWidest().getBounds();
    }

    void ProbeRenderer::setStorage(ProbeStorage* storage)
    {
        m_storage = storage;
    }

    void ProbeRenderer::forgetPictures()
    {
        m_cache.clear();
        m_readback.clear();
        m_lightReadback.clear();
        resetGrids();

        if(m_storage)
            m_storage->stopLoading();
    }

    ProbeKind ProbeRenderer::getPictureKind() const
    {
        return {m_lightProbes.spacing, m_lightProbes.detail, m_settings.detail};
    }

    const ProbeIndex* ProbeRenderer::findSaved() const
    {
        return m_storage && m_cache.getLimit() > 0 ? m_storage->findIndex(getPictureKind()) : nullptr;
    }

    bool ProbeRenderer::isMemoryTight() const
    {
        return m_cache.getNewBytes() > m_cache.getLimit() / 2;
    }

    void ProbeRenderer::savePictures(const WorldLook& scene)
    {
        if(!m_active || !m_storage)
            return;

        m_storage->save(getPictureKind(), m_lighting, scene, m_cache, getTime());
        m_saveTime = m_time;

        if(m_fillResult && !m_fillStatus.isFilling())
            m_storage->saveFill(*std::exchange(m_fillResult, std::nullopt));
    }

    bool ProbeRenderer::wantsToSaveSettled() const
    {
        constexpr double k_pauseSeconds = 2.0;

        if(!m_active || !m_storage || !m_fillStatus.isFilling() || m_storage->isWriting() || m_storage->hasFailed())
            return false;

        return m_time - m_saveTime > k_pauseSeconds || isMemoryTight();
    }

    void ProbeRenderer::saveSettled(const WorldLook& scene)
    {
        constexpr double k_settleSeconds = 4.0;

        m_storage->save(getPictureKind(), m_lighting, scene, m_cache, isMemoryTight() ? m_time : m_time - k_settleSeconds);
        m_saveTime = m_time;
    }

    void ProbeRenderer::loadPictures(const math::Vec3& viewer)
    {
        if(!m_storage)
            return;

        const ProbeIndex* saved = findSaved();
        const auto sortFrom = [this](size_t first) { std::ranges::sort(m_wishes.begin() + static_cast<std::ptrdiff_t>(first), m_wishes.end(), {}, &ProbeWish::distance); };

        m_wishes.clear();
        m_grids.addWishes(viewer, m_wishes);
        sortFrom(0);

        const size_t neededCount = m_wishes.size();

        if(m_sceneFill.isActive())
            m_sceneFill.addWishes(m_wishes);
        else if(saved && !isTouring())
            m_grids.addWishesAhead(viewer, *saved, m_wishes);

        sortFrom(neededCount);

        const uint64_t limit = m_cache.getLimit();
        const bool isFilling = m_fillStatus.isFilling();
        m_storage->load(getPictureKind(), m_cache, m_wishes, {.maxBytes = isFilling ? limit / 2 : limit, .keepsNew = isFilling}, m_time);
    }

    const ProbeRenderer::Stats& ProbeRenderer::getStats() const
    {
        return m_stats;
    }

    double ProbeRenderer::getTime() const
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
    }

    gpu::Extent2D ProbeRenderer::getBlockExtent(uint32_t columns, uint32_t count) const
    {
        return {std::min(columns, count) * k_probeFacesX * m_lightProbes.detail, divideUp(count, columns) * k_probeFacesY * m_lightProbes.detail};
    }

    void ProbeRenderer::resizeTargets()
    {
        gpu::Extent2D looks{1, 1};
        gpu::Extent2D relights{1, 1};
        gpu::Extent2D surfaces{1, 1};
        gpu::Extent2D distance{1, 1};
        gpu::Extent2D irradiance{1, 1};
        gpu::Extent2D reflection{1, 1};
        gpu::Extent2D savedLight{1, 1};

        m_stats = {};
        m_targetCounts = getTargetCounts();

        if(m_active)
        {
            const uint32_t probes = m_grids.getProbeCount();
            const uint32_t relightCount = std::min(m_targetCounts.relights, probes);

            const uint32_t squareColumns = std::max(static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<float>(probes) * k_probeFacesY / k_probeFacesX))), 1u);
            m_columns = std::bit_floor(squareColumns + squareColumns / 2);

            const uint32_t rows = divideUp(probes, m_columns);

            looks = getBlockExtent(k_lookColumns, std::min(m_targetCounts.looks, probes));
            relights = getBlockExtent(k_relightColumns, relightCount);
            surfaces = getBlockExtent(m_columns, probes);
            distance = {m_columns * k_distanceTile, rows * k_distanceTile};
            irradiance = {m_columns * k_irradianceTile, rows * k_irradianceTile};
            reflection = {m_columns * k_reflectionTile, rows * k_reflectionTile};
            savedLight = {k_lightColumns * ProbeLight::k_side, divideUp(m_targetCounts.lights, k_lightColumns) * ProbeLight::k_side};

            m_stats.probes = probes;
            m_stats.memoryBytes = getTexels(surfaces) * k_surfaceBytes + getTexels(looks) * (k_surfaceBytes + 4) + getTexels(relights) * 8
                + getTexels(distance) * 4 + getTexels(irradiance) * 9 + getTexels(reflection) * 9 + getTexels(savedLight) * 4;
        }

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
        {
            m_graph->resizeTarget(m_lookTargets[i], looks);
            m_graph->resizeTarget(m_surfaces[i], surfaces);
        }

        m_graph->resizeTarget(m_lookDepth, looks);
        m_graph->resizeTarget(m_radiance, relights);
        m_graph->resizeTarget(m_distance, distance);
        m_graph->resizeTarget(m_irradiance, irradiance);
        m_graph->resizeTarget(m_skyVisibility, irradiance);
        m_graph->resizeTarget(m_reflection, reflection);
        m_graph->resizeTarget(m_reflectionSky, reflection);
        m_graph->resizeTarget(m_savedLight, savedLight);
    }

    bool ProbeRenderer::hasTargets() const
    {
        const auto exists = [this](graph::TargetHandle target) { return m_graph->getTexture(target).valid(); };

        return m_graph && std::all_of(m_lookTargets.begin(), m_lookTargets.end(), exists) && std::all_of(m_surfaces.begin(), m_surfaces.end(), exists)
            && exists(m_lookDepth) && exists(m_radiance) && exists(m_distance) && exists(m_irradiance) && exists(m_skyVisibility)
            && exists(m_reflection) && exists(m_reflectionSky) && exists(m_savedLight);
    }

    void ProbeRenderer::update(const Camera& camera, std::span<const math::AABB> sceneChanges)
    {
        if(m_storage)
            m_storage->update(&m_cache);

        if(!m_active)
            return;

        m_time = getTime();

        if(!sceneChanges.empty())
        {
            m_changeTime = m_time;

            if(!m_fillStatus.isFilling())
                m_fillStatus = {};
        }

        forget(sceneChanges);

        if(const std::optional<math::Vec3> stop = getTourStop())
            m_grids.goTo(*stop);
        else
            m_grids.follow(camera.getPosition(), m_tour.isActive());

        if(m_graph && m_targetCounts != getTargetCounts())
            resizeTargets();
    }

    void ProbeRenderer::startSceneFill(const math::Vec3& viewer, const SceneLook& scene)
    {
        if(!m_active || m_waiting || m_settings.cacheMegabytes == 0)
            return;

        std::vector<float> spacings;

        for(const ProbeGrid& grid : m_grids.getGrids())
            spacings.push_back(grid.getSpacing());

        m_tour.stop();
        m_sceneFill.start(viewer, std::move(spacings), m_lightProbes.detail, scene, getTime());
        m_fillStatus = {ProbeFillStatus::State::Filling};
        m_fillResult = ProbeFillResult{.kind = getPictureKind(), .scene = scene};
        m_memoryFull = false;

        if(m_storage)
            m_storage->forgetFailure();
    }

    void ProbeRenderer::stopSceneFill()
    {
        if(!m_fillStatus.isFilling())
            return;

        if(m_sceneFill.isActive())
            m_fillStatus.filledPlaces = static_cast<uint32_t>(m_sceneFill.findFilled(m_cache, findSaved()).size());

        m_fillStatus.state = ProbeFillStatus::State::Stopped;
        m_fillResult.reset();
        m_sceneFill.stop();
        m_tour.stop();
    }

    const ProbeFillStatus& ProbeRenderer::getFillStatus() const
    {
        return m_fillStatus;
    }

    bool ProbeRenderer::isTouring() const
    {
        return m_tour.isActive();
    }

    std::optional<math::Vec3> ProbeRenderer::getTourStop() const
    {
        return m_tour.isActive() && m_tourStep != TourStep::Return ? std::optional(m_tour.getStop()) : std::nullopt;
    }

    void ProbeRenderer::updateSceneFill(const math::Vec3& viewer)
    {
        if(m_fillStatus.isFilling() && m_storage && m_storage->hasFailed())
        {
            stopSceneFill();
            m_fillStatus.state = ProbeFillStatus::State::DiskFull;
        }

        if(!m_sceneFill.isActive())
            return;

        m_fillStatus.foundPlaces = m_sceneFill.getFoundCount();
        m_fillStatus.filledPlaces = m_fillStatus.foundPlaces - std::min(m_sceneFill.getWaitingCount(), m_fillStatus.foundPlaces);
        m_fillStatus.uncheckedPlaces = m_sceneFill.getUncheckedCount();

        if(m_memoryFull)
            endSceneFill(ProbeFillStatus::State::MemoryFull, viewer);
        else if(!m_sceneFill.hasWork() && m_readback.isEmpty() && !m_sceneFill.startAgain(m_cache, findSaved()))
            endSceneFill(ProbeFillStatus::State::Finished, viewer);
    }

    void ProbeRenderer::endSceneFill(ProbeFillStatus::State state, const math::Vec3& viewer)
    {
        const std::vector<ProbeCell> filled = m_sceneFill.findFilled(m_cache, findSaved());

        m_fillStatus = {state, m_sceneFill.getFoundCount(), static_cast<uint32_t>(filled.size())};
        m_sceneFill.stop();

        if(state == ProbeFillStatus::State::Finished)
            m_fillResult->add(filled);
        else
            m_fillResult.reset();

        if(!filled.empty())
            startTour(filled, viewer);
    }

    void ProbeRenderer::startTour(std::span<const ProbeCell> cells, const math::Vec3& viewer)
    {
        std::vector<ProbeTour::Area> areas;

        for(const ProbeGrid& grid : m_grids.getGrids())
            areas.push_back({grid.getCount(), grid.getSpacing()});

        m_tour.start(cells, std::move(areas), viewer);
        m_tourStep = m_tour.goOn() ? TourStep::Restore : TourStep::Return;
        m_stateAfterTour = m_fillStatus.state;
        m_fillStatus.state = ProbeFillStatus::State::Lighting;
    }

    void ProbeRenderer::continueTour(bool restores)
    {
        if(!m_tour.isActive())
            return;

        switch(m_tourStep)
        {
            case TourStep::Restore:
                if(restores)
                    break;

                m_tourStep = TourStep::Relight;
                m_tourRelights = k_tourRelightRounds * std::max(divideUp(m_grids.getLookedCount(), k_maxRelights), 1u);
                break;
            case TourStep::Relight:
                if(--m_tourRelights > 0)
                    break;

                m_tourStep = TourStep::Read;
                m_tourCells = m_tour.takeCells();
                break;
            case TourStep::Read:
                if(!m_tourCells.empty() || !m_lightReadback.isEmpty())
                    break;

                m_tourStep = m_tour.goOn() ? TourStep::Restore : TourStep::Return;
                m_fillStatus.litPlaces = m_tour.getCellCount() - m_tour.getOpenCount();
                break;
            case TourStep::Return:
                if(restores)
                    break;

                m_tour.stop();
                m_fillStatus.state = m_stateAfterTour;
                break;
        }
    }

    void ProbeRenderer::chooseFillPlaces()
    {
        m_sceneFill.take(getLookCount(), m_cache, findSaved(), m_fillPlaces);

        if(!m_fillPlaces.empty() && !makeRoomForFill())
            return;

        for(const ProbeFill::Place& place : m_fillPlaces)
            m_lookPlaces.push_back({place.cell, place.position, m_time, place.moves, true});
    }

    bool ProbeRenderer::makeRoomForFill()
    {
        constexpr uint64_t k_photosUnderWay = uint64_t(k_maxLooks) * (gpu::CommandQueue::k_framesInFlight + 1);

        const uint64_t bytes = k_photosUnderWay * ProbeCache::getBytes(getPictureWords());

        if(m_storage ? m_cache.makeRoom(bytes, m_time, false) : m_cache.makeRoom(bytes, m_sceneFill.getUseTime(), true))
            return true;

        m_memoryFull = !m_storage || bytes > m_cache.getLimit();
        return false;
    }

    void ProbeRenderer::forget(std::span<const math::AABB> changedObjects)
    {
        m_changes.clear();

        for(const math::AABB& bounds : changedObjects)
        {
            const math::Vec3 reach(math::length(math::extents(bounds)) * k_changeReach + m_lightProbes.spacing);
            m_changes.push_back({bounds.min - reach, bounds.max + reach});
        }

        if(m_changes.size() > k_maxChanges)
            mergeChanges();

        std::vector<ProbeCache::Pictures> forgotten;

        for(const math::AABB& area : m_changes)
        {
            m_grids.markChanged(area);
            std::ranges::move(m_cache.forget(area, m_lightProbes.spacing), std::back_inserter(forgotten));
            m_readback.forget(area);

            if(m_storage)
                m_storage->forget(area);
        }

        if(!forgotten.empty())
            m_threadPool.submit([forgotten = std::move(forgotten)]() mutable { forgotten.clear(); });
    }

    void ProbeRenderer::mergeChanges()
    {
        std::map<std::optional<CellPlace>, math::AABB> merged;

        for(const math::AABB& area : m_changes)
        {
            const auto [known, isNew] = merged.try_emplace(CellPlace::find(math::center(area)), area);
            known->second = math::merge(known->second, area);
        }

        m_changes.clear();
        std::ranges::transform(merged, std::back_inserter(m_changes), [](const auto& entry) { return entry.second; });

        if(m_changes.size() <= k_maxChanges)
            return;

        for(const math::AABB& area : m_changes)
            m_changes.front() = math::merge(m_changes.front(), area);

        m_changes.resize(1);
    }

    size_t ProbeRenderer::getPictureWords() const
    {
        return size_t(k_probeFacesX) * k_probeFacesY * m_lightProbes.detail * m_lightProbes.detail * k_surfaceBytes / sizeof(uint32_t);
    }

    uint32_t ProbeRenderer::getLookCount() const
    {
        return m_sceneFill.isActive() ? k_maxLooks : m_settings.looksPerFrame;
    }

    uint32_t ProbeRenderer::getRelightCount() const
    {
        return m_tour.isActive() ? k_maxRelights : std::max(m_settings.relightsPerFrame, getLookCount() * 2);
    }

    ProbeRenderer::TargetCounts ProbeRenderer::getTargetCounts() const
    {
        return {getLookCount(), getRelightCount(), m_tour.isActive() ? k_maxTourLightSaves : k_maxLightSaves};
    }

    uint32_t ProbeRenderer::getRestoreCount(const gpu::CommandList& commands) const
    {
        const uint64_t freeMemory = commands.getFreeFrameMemory();

        if(freeMemory <= k_reservedFrameMemory)
            return 0;

        const uint64_t fitting = (freeMemory - k_reservedFrameMemory) / 4 * 3 / ((getPictureWords() + ProbeLight::k_wordCount) * sizeof(uint32_t));

        return std::min({static_cast<uint32_t>(fitting), k_maxRestores, getRelightCount() - getLookCount()});
    }

    float ProbeRenderer::getSunShadowRadius() const
    {
        if(!m_active)
            return 0.0f;

        const ProbeGrid& grid = m_grids.getWidest();
        return static_cast<float>(grid.getCount().x) * grid.getSpacing() * 0.5f + k_sunShadowMargin;
    }

    bool ProbeRenderer::isNear(const LightBounds& bounds) const
    {
        if(!m_active)
            return false;

        const ProbeGrid& grid = m_grids.getWidest();
        const math::Vec3 low = math::Vec3(grid.getFirstCell()) * grid.getSpacing();
        const math::Vec3 high = math::Vec3(grid.getFirstCell() + grid.getCount() - 1) * grid.getSpacing();
        float distanceSquared = 0.0f;

        for(int axis = 0; axis < 3; ++axis)
        {
            const float outside = std::max({low[axis] - bounds.position[axis], bounds.position[axis] - high[axis], 0.0f});
            distanceSquared += outside * outside;
        }

        const float reach = bounds.radius + k_lightMargin;
        return distanceSquared <= reach * reach;
    }

    void ProbeRenderer::fill(gpu::CommandList& commands, const RenderScene& scene, const ScenePrograms& programs, const Camera& camera, uint64_t sceneData, GpuDrawList& drawList, uint64_t counter)
    {
        m_stats.looks = 0;
        m_stats.restores = 0;

        if(!m_active || sceneData == 0 || !hasTargets())
            return;

        const ProbeIndex* saved = findSaved();

        m_readback.collect([this](const ProbeReadback::Look& look, std::span<const uint32_t> pictures) { receive(look, pictures); });
        m_lightReadback.collect([this, saved](const ProbeLightReadback::Place& place, const ProbeLight& light) { m_cache.storeLight(place.cell, place.position, light, m_time, saved && saved->contains(place.cell)); });
        measureLooks(commands);

        const bool fillsScene = m_sceneFill.isActive();
        const double freshTime = m_settings.restWhenStill ? m_changeTime : m_time;
        m_grids.choosePictures(m_waiting || fillsScene || isTouring() ? 0 : getLookCount(), getRestoreCount(commands), camera.getPosition(), m_time, freshTime, m_cache, saved, m_looks, m_restores);
        loadPictures(camera.getPosition());

        const bool restores = !m_restores.empty() || m_grids.isWaitingForFiles();
        const uint32_t relightCount = getRelightCount();
        const size_t pictureCount = m_restores.size() + m_looks.size();
        const gpu::FrameMemory pictureTiles = commands.allocateFrameMemory(pictureCount * sizeof(TileGpuData), 16);
        const gpu::FrameMemory relightTiles = commands.allocateFrameMemory(relightCount * sizeof(TileGpuData), 16);

        if((pictureCount > 0 && !pictureTiles.valid()) || !relightTiles.valid())
            return;

        const size_t litRestores = restore(commands, static_cast<TileGpuData*>(pictureTiles.data));

        m_lookPlaces.clear();

        for(const uint32_t probe : m_looks)
        {
            const math::Vec3 position = m_grids.getLookPosition(probe);
            m_lookPlaces.push_back({.cell = m_grids.getCell(probe), .position = position, .time = m_time, .isIncomplete = m_gaps.contains(position)});
        }

        if(fillsScene)
            chooseFillPlaces();

        m_lookPipelines.update(scene.getBatches(), programs);
        look(commands, scene, drawList, counter);

        if(fillsScene)
            m_sceneFill.giveBack(std::span(m_fillPlaces).subspan(m_lookPlaces.size()));
        else
            m_looks.resize(m_lookPlaces.size());

        TileGpuData* lookTiles = static_cast<TileGpuData*>(pictureTiles.data) + m_restores.size();

        for(size_t i = 0; i < m_looks.size(); ++i)
        {
            m_grids.markLooked(m_looks[i], m_time);

            if(m_lookPlaces[i].isIncomplete)
                m_grids.markIncomplete(m_looks[i]);

            *lookTiles++ = makeTile(m_looks[i]);
        }

        remember(commands, pictureTiles.deviceAddress);
        restoreLight(commands, pictureTiles.deviceAddress, litRestores);
        save(commands);
        chooseRelights(restores);

        TileGpuData* tiles = static_cast<TileGpuData*>(relightTiles.data);

        for(const uint32_t probe : m_relights)
        {
            const float blend = m_grids.relight(probe, m_time, m_lightProbes.reactionSpeed);

            TileGpuData& tile = *tiles++;
            tile = makeTile(probe);
            tile.blend = isTouring() ? 1.0f : blend;
        }

        relight(commands, sceneData, relightTiles.deviceAddress);
        saveLight(commands);
        continueTour(restores);
        updateSceneFill(camera.getPosition());

        m_filled = m_filled || !m_looks.empty() || !m_restores.empty();
        m_stats.looks = static_cast<uint32_t>(m_lookPlaces.size());
        m_stats.restores = static_cast<uint32_t>(m_restores.size());
        m_stats.readyProbes = m_grids.getReadyCount();
        m_stats.cachedProbes = m_cache.getCount();
        m_stats.cacheBytes = m_cache.getMemoryBytes();
        m_stats.savedProbes = saved ? saved->getPhotoCount() : 0;
        m_stats.savedBytes = saved ? saved->getBytes() : 0;
    }

    ProbeRenderer::TileGpuData ProbeRenderer::makeTile(uint32_t probe) const
    {
        TileGpuData tile;
        tile.position = m_grids.getPosition(probe);
        tile.slot = probe;
        tile.maxDistance = m_grids.getSpacing(probe) * k_distanceReach;
        return tile;
    }

    void ProbeRenderer::receive(const ProbeReadback::Look& look, std::span<const uint32_t> pictures)
    {
        if(look.cell.grid >= m_grids.getGrids().size())
            return;

        if(look.fillsScene)
        {
            receiveFilled(look, pictures);
            return;
        }

        std::optional<uint32_t> probe = m_grids.find(look.cell);

        if(probe && m_grids.getPosition(*probe) != look.position)
            probe.reset();

        if(probe ? m_grids.hasToMove(*probe) : look.isIncomplete)
            return;

        if(!probe || m_grids.needsPlaceCheck(*probe))
        {
            const float spacing = m_grids.getGrids()[look.cell.grid].getSpacing();
            const math::Vec3 offset = look.position - math::Vec3(look.cell.cell) * spacing;
            const std::optional<math::Vec3> better = m_placement.findBetterOffset(pictures, m_lightProbes.detail, offset, spacing);

            if(better && (!probe || m_grids.move(*probe, *better)))
                return;
        }

        if(probe)
            m_grids.markPlaced(*probe);

        if(!look.isIncomplete)
            m_cache.store(look.cell, look.position, look.time, look.time, pictures);
    }

    void ProbeRenderer::receiveFilled(const ProbeReadback::Look& look, std::span<const uint32_t> pictures)
    {
        m_sceneFill.explore(look.position, pictures);

        if(!m_sceneFill.isWanted(look.cell))
            return;

        if(look.moves < ProbePlacement::k_maxMoves)
        {
            const float spacing = m_grids.getGrids()[look.cell.grid].getSpacing();
            const math::Vec3 origin = math::Vec3(look.cell.cell) * spacing;

            if(const std::optional<math::Vec3> better = m_placement.findBetterOffset(pictures, m_lightProbes.detail, look.position - origin, spacing))
            {
                const ProbeFill::Place place{look.cell, origin + *better, look.moves + 1};
                m_sceneFill.giveBack({&place, 1});
                return;
            }
        }

        m_cache.store(look.cell, look.position, look.time, m_sceneFill.makeUseTime(), pictures);
    }

    void ProbeRenderer::chooseRelights(bool restores)
    {
        const bool pauses = isTouring() && (m_tourStep == TourStep::Restore || m_tourStep == TourStep::Read);

        if(pauses)
            m_relights.clear();
        else
            m_grids.chooseRelights(getRelightCount(), m_time, restores, m_relights);
    }

    const ProbeLight* ProbeRenderer::findSavedLight(uint32_t probe) const
    {
        const ProbeCache::Pictures* pictures = m_cache.find(m_grids.getCell(probe));
        return pictures && pictures->light && pictures->light->lighting.isSimilar(m_lighting) ? pictures->light.get() : nullptr;
    }

    size_t ProbeRenderer::restore(gpu::CommandList& commands, TileGpuData* tiles)
    {
        const size_t wordsWithoutGlow = size_t(2) * k_probeFacesX * k_probeFacesY * m_lightProbes.detail * m_lightProbes.detail;
        const auto unlit = std::stable_partition(m_restores.begin(), m_restores.end(), [this](uint32_t probe) { return findSavedLight(probe) != nullptr; });
        const auto litCount = static_cast<size_t>(unlit - m_restores.begin());
        size_t finished = 0;

        for(const uint32_t probe : m_restores)
        {
            const ProbeCache::Pictures* pictures = m_cache.use(m_grids.getCell(probe), m_time);

            if(!pictures)
                break;

            const std::span<const uint32_t> words = *pictures->words;
            const std::span<const uint32_t> light = finished < litCount ? std::span<const uint32_t>(pictures->light->words) : std::span<const uint32_t>();
            const gpu::FrameMemory memory = commands.allocateFrameMemory(words.size_bytes() + light.size_bytes(), 16);

            if(!memory.valid())
                break;

            std::memcpy(memory.data, words.data(), words.size_bytes());
            m_grids.markRestored(probe, pictures->position, pictures->lookTime);

            if(!light.empty())
            {
                std::memcpy(static_cast<uint32_t*>(memory.data) + words.size(), light.data(), light.size_bytes());
                m_grids.markLit(probe, m_time);
            }

            TileGpuData tile = makeTile(probe);
            tile.pictures = memory.deviceAddress;
            tile.hasGlow = words.size() > wordsWithoutGlow ? 1 : 0;
            tile.light = memory.deviceAddress + words.size_bytes();
            tiles[finished++] = tile;
        }

        m_restores.resize(finished);
        return std::min(litCount, finished);
    }

    DetailLimit ProbeRenderer::getDetailLimit(const math::Vec3& viewer) const
    {
        constexpr float k_allowedPixels = 0.5f;

        const DetailLimit limit{.viewer = viewer, .errorPerMetre = k_allowedPixels * 2.0f / static_cast<float>(m_lightProbes.detail)};
        return limit.at(m_settings.detail);
    }

    void ProbeRenderer::measureLooks(const gpu::CommandList& commands)
    {
        const gpu::GpuZoneStats* zone = commands.findFinishedZone(k_lookZone);

        if(!zone || zone->work == 0 || zone->ms <= 0.0f)
            return;

        m_lookMs = std::lerp(m_lookMs, static_cast<double>(zone->ms), k_newMeasurementWeight);
        m_lookTriangles = std::lerp(m_lookTriangles, static_cast<double>(zone->work), k_newMeasurementWeight);

        const double restOfFrameMs = commands.getFinishedFrameMs() - zone->ms;
        m_lookBudgetMs = std::max(restOfFrameMs * k_lookBudgetShare, k_leastLookBudgetMs);
    }

    const LightBlockers& ProbeRenderer::countBlockers(const RenderScene& scene, const math::Vec3& position)
    {
        if(m_countedPosition != position)
        {
            m_countedBlockers = scene.countLightBlockers(position, k_viewDistance, getDetailLimit(position));
            m_countedPosition = position;
        }

        return m_countedBlockers;
    }

    double ProbeRenderer::getExpectedMs(uint64_t triangles) const
    {
        return m_lookTriangles > 0.0 ? static_cast<double>(triangles) * m_lookMs / m_lookTriangles : 0.0;
    }

    uint64_t ProbeRenderer::limitLooks(const RenderScene& scene)
    {
        const double budgetMs = m_sceneFill.isActive() ? k_fillLookBudgetMs : m_lookBudgetMs;
        uint64_t triangles = 0;
        uint64_t cost = 0;
        size_t count = 0;

        while(count < m_lookPlaces.size() && cost < k_maxLookCost)
        {
            const LightBlockers& blockers = countBlockers(scene, m_lookPlaces[count].position);

            if(count > 0 && getExpectedMs(triangles + blockers.triangles) > budgetMs)
                break;

            triangles += blockers.triangles;
            cost += blockers.triangles + blockers.items * k_trianglesPerItem;
            ++count;
        }

        m_lookPlaces.resize(count);
        return triangles;
    }

    void ProbeRenderer::look(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, uint64_t counter)
    {
        if(m_lookPlaces.empty())
            return;

        const uint64_t triangles = limitLooks(scene);
        const gpu::GpuZone zone(commands, k_lookZone, triangles);
        const size_t looksPerCull = drawList.getMaxViews(scene) / k_probeFaces.size();
        size_t finished = 0;

        while(finished < m_lookPlaces.size())
        {
            const size_t count = std::min(looksPerCull, m_lookPlaces.size() - finished);

            if(!lookFrom(commands, scene, drawList, counter, finished, count))
                break;

            finished += count;
        }

        m_lookPlaces.resize(finished);

        for(const graph::TargetHandle target : m_lookTargets)
        {
            if(finished > 0)
                commands.transition(m_graph->getTexture(target), gpu::TextureState::Sampled);
        }
    }

    bool ProbeRenderer::lookFrom(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, uint64_t counter, size_t firstLook, size_t count)
    {
        if(commands.getFreeFrameMemory() < k_reservedFrameMemory)
            return false;

        static_assert(offsetof(LookGpuData, boxValues) == 16 && offsetof(LookGpuData, ground) == 24 && sizeof(LookGpuData) == 48, "LookGpuData must match the ProbeLook block in probe_look.frag");

        const gpu::FrameMemory lookMemory = commands.allocateFrameMemory(count * sizeof(LookGpuData), 16);

        if(!lookMemory.valid())
            return false;

        const math::Mat4 projection = math::perspective(math::radians(90.0f), 1.0f, k_nearPlane, k_viewDistance);
        auto* looks = static_cast<LookGpuData*>(lookMemory.data);

        drawList.clear();
        m_lookMatrices.clear();

        for(size_t look = 0; look < count; ++look)
        {
            const math::Vec3& position = m_lookPlaces[firstLook + look].position;
            looks[look] = {.position = position, .boxValues = scene.getBoxValuesAddress(), .ground = scene.getGround()};

            for(const ProbeFace& face : k_probeFaces)
            {
                const math::Mat4& matrix = m_lookMatrices.emplace_back(projection * math::lookAt(position, position + face.forward, face.up));
                drawList.addView(math::makeFrustum(matrix), getDetailLimit(position), DrawFilter::SolidObjects, counter);
            }
        }

        if(!drawList.cull(commands, scene, false))
            return false;

        std::array<gpu::ColorAttachment, k_surfaceCount> colors;

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
        {
            colors[i].texture = m_graph->getTexture(m_lookTargets[i]);

            if(firstLook == 0)
                colors[i].clear = gpu::ClearColor{i == k_distanceSurface ? k_missDistance : 0.0f, 0.0f, 0.0f, 0.0f};
        }

        if(!commands.beginRendering(colors, {m_graph->getTexture(m_lookDepth)}))
            return false;

        for(uint32_t view = 0; view < m_lookMatrices.size(); ++view)
        {
            const uint32_t look = view / static_cast<uint32_t>(k_probeFaces.size());
            const uint32_t face = view % static_cast<uint32_t>(k_probeFaces.size());
            const uint32_t tile = static_cast<uint32_t>(firstLook) + look;

            gpu::Rect2D rect;
            rect.x = static_cast<int32_t>(((tile % k_lookColumns) * k_probeFacesX + face % k_probeFacesX) * m_lightProbes.detail);
            rect.y = static_cast<int32_t>(((tile / k_lookColumns) * k_probeFacesY + face / k_probeFacesX) * m_lightProbes.detail);
            rect.width = m_lightProbes.detail;
            rect.height = m_lightProbes.detail;

            commands.setViewport(rect);
            commands.setScissor(rect);
            drawList.record(commands, scene, view, m_lookMatrices[view], m_lookPipelines, lookMemory.deviceAddress + look * sizeof(LookGpuData));
        }

        commands.endRendering();
        return true;
    }

    void ProbeRenderer::remember(gpu::CommandList& commands, uint64_t tiles)
    {
        if(m_looks.empty() && m_restores.empty())
            return;

        const gpu::GpuZone zone(commands, "Probe surfaces");

        FillPush push = makePush(m_surfaces[0], tiles);
        push.tileSize[0] = k_probeFacesX * m_lightProbes.detail;
        push.tileSize[1] = k_probeFacesY * m_lightProbes.detail;
        push.sourceColumns = k_lookColumns;

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
            push.sources[i] = m_graph->getTextureIndex(m_lookTargets[i]);

        if(beginTargets(commands, m_surfaces, !m_filled))
        {
            drawTiles(commands, m_restorePipeline, push, m_restores.size());

            push.tiles += m_restores.size() * sizeof(TileGpuData);
            drawTiles(commands, m_storePipeline, push, m_looks.size());
            endTargets(commands, m_surfaces);
        }

        push = makePush(m_distance, tiles);
        push.tileSize[0] = k_distanceTile;
        push.tileSize[1] = k_distanceTile;
        push.sourceColumns = m_columns;
        push.sourceBySlot = 1;
        push.sources[0] = m_graph->getTextureIndex(m_surfaces[k_distanceSurface]);

        const std::array targets{m_distance};

        if(beginTargets(commands, targets, !m_filled))
        {
            drawTiles(commands, m_distancePipeline, push, m_restores.size() + m_looks.size());
            endTargets(commands, targets);
        }
    }

    void ProbeRenderer::restoreLight(gpu::CommandList& commands, uint64_t tiles, size_t count)
    {
        if(count == 0)
            return;

        const gpu::GpuZone zone(commands, "Probe light restore");

        const auto draw = [&](graph::TargetHandle light, graph::TargetHandle sky, uint32_t tileSize)
        {
            FillPush push = makePush(light, tiles);
            push.tileSize[0] = tileSize;
            push.tileSize[1] = tileSize;

            const std::array targets{light, sky};

            if(!beginTargets(commands, targets, !m_hasLight))
                return;

            drawTiles(commands, m_restoreLightPipeline, push, count);
            endTargets(commands, targets);
        };

        draw(m_irradiance, m_skyVisibility, k_irradianceTile);
        draw(m_reflection, m_reflectionSky, k_reflectionTile);
        m_hasLight = true;
    }

    void ProbeRenderer::chooseSettledLights()
    {
        constexpr double k_roundSeconds = 8.0;
        constexpr double k_settleSeconds = 2.0;

        const uint32_t probes = m_grids.getProbeCount();
        const double seconds = m_time - std::exchange(m_lightSaveTime, m_time);
        m_lightBudget = std::min(m_lightBudget + seconds * probes / k_roundSeconds, static_cast<double>(k_maxLightSaves));

        if(m_time - m_lightingTime < k_settleSeconds)
            return;

        for(; m_lightBudget >= 1.0; m_lightBudget -= 1.0)
        {
            m_lightCursor = (m_lightCursor + 1) % probes;

            if(m_grids.hasSettled(m_lightCursor, m_time))
                addLightPlace(m_lightCursor);
        }
    }

    void ProbeRenderer::chooseTourLights()
    {
        for(uint32_t i = 0; i < k_maxTourLightSaves && !m_tourCells.empty(); ++i)
        {
            const std::optional<uint32_t> probe = m_grids.find(m_tourCells.back());
            m_tourCells.pop_back();

            if(probe && m_grids.isReady(*probe))
                addLightPlace(*probe);
        }
    }

    void ProbeRenderer::addLightPlace(uint32_t probe)
    {
        if(m_grids.isIncomplete(probe) || m_gaps.contains(m_grids.getPosition(probe)))
            return;

        const ProbeCell cell = m_grids.getCell(probe);
        const ProbeIndex* saved = findSaved();

        if(!m_cache.contains(cell) && !(saved && saved->contains(cell)))
            return;

        m_lightPlaces.push_back({cell, m_grids.getPosition(probe)});
        m_probesToSave.push_back(probe);
    }

    void ProbeRenderer::saveLight(gpu::CommandList& commands)
    {
        m_lightPlaces.clear();
        m_probesToSave.clear();

        if(!isTouring())
            chooseSettledLights();
        else if(m_tourStep == TourStep::Read)
            chooseTourLights();

        if(m_lightPlaces.empty())
            return;

        const gpu::FrameMemory memory = commands.allocateFrameMemory(m_probesToSave.size() * sizeof(TileGpuData), 16);

        if(!memory.valid())
            return;

        TileGpuData* tiles = static_cast<TileGpuData*>(memory.data);

        for(const uint32_t probe : m_probesToSave)
            *tiles++ = makeTile(probe);

        const gpu::GpuZone zone(commands, "Probe light save");

        FillPush push = makePush(m_savedLight, memory.deviceAddress);
        push.tileSize[0] = ProbeLight::k_side;
        push.tileSize[1] = ProbeLight::k_side;
        push.targetColumns = k_lightColumns;
        push.targetBySlot = 0;
        push.sourceColumns = m_columns;
        push.sources[0] = m_graph->getTextureIndex(m_irradiance);
        push.sources[1] = m_graph->getTextureIndex(m_skyVisibility);
        push.sources[2] = m_graph->getTextureIndex(m_reflection);
        push.sources[3] = m_graph->getTextureIndex(m_reflectionSky);

        const std::array targets{m_savedLight};

        if(!beginTargets(commands, targets, true))
            return;

        drawTiles(commands, m_saveLightPipeline, push, m_probesToSave.size());
        endTargets(commands, targets);

        m_lightReadback.save(commands, m_graph->getTexture(m_savedLight), m_graph->getExtent(m_savedLight), m_lighting, m_lightPlaces);
    }

    void ProbeRenderer::save(gpu::CommandList& commands)
    {
        const bool isNeeded = m_settings.cacheMegabytes > 0 || std::any_of(m_looks.begin(), m_looks.end(), [this](uint32_t probe) { return m_grids.needsPlaceCheck(probe); });

        if(m_lookPlaces.empty() || !isNeeded)
            return;

        const gpu::GpuZone zone(commands, "Probe save");

        std::array<gpu::TextureHandle, k_surfaceCount> surfaces;

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
            surfaces[i] = m_graph->getTexture(m_lookTargets[i]);

        ProbeReadback::Layout layout;
        layout.extent = m_graph->getExtent(m_lookTargets[0]);
        layout.tile = {k_probeFacesX * m_lightProbes.detail, k_probeFacesY * m_lightProbes.detail};
        layout.columns = k_lookColumns;

        if(m_readback.save(commands, surfaces, layout, m_lookPlaces))
            return;

        for(const uint32_t probe : m_looks)
            m_grids.markPlaced(probe);
    }

    void ProbeRenderer::relight(gpu::CommandList& commands, uint64_t sceneData, uint64_t tiles)
    {
        if(m_relights.empty())
            return;

        const gpu::GpuZone zone(commands, "Probe relight");

        FillPush push = makePush(m_radiance, tiles);
        push.tileSize[0] = k_probeFacesX * m_lightProbes.detail;
        push.tileSize[1] = k_probeFacesY * m_lightProbes.detail;
        push.targetColumns = k_relightColumns;
        push.targetBySlot = 0;
        push.sourceColumns = m_columns;
        push.sourceBySlot = 1;
        push.scene = sceneData;
        push.bounceStrength = m_lightProbes.bounceStrength;
        push.glowStrength = m_lightProbes.glowStrength;
        push.manyBounces = m_settings.manyBounces ? 1 : 0;

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
            push.sources[i] = m_graph->getTextureIndex(m_surfaces[i]);

        const std::array radiance{m_radiance};

        if(beginTargets(commands, radiance, true))
        {
            drawTiles(commands, m_relightPipeline, push, m_relights.size());
            endTargets(commands, radiance);
        }

        push = makePush(m_irradiance, tiles);
        push.tileSize[0] = k_irradianceTile;
        push.tileSize[1] = k_irradianceTile;
        push.sourceColumns = k_relightColumns;
        push.sources[0] = m_graph->getTextureIndex(m_radiance);

        const std::array irradiance{m_irradiance, m_skyVisibility};

        if(beginTargets(commands, irradiance, !m_hasLight))
        {
            drawTiles(commands, m_irradiancePipeline, push, m_relights.size());
            endTargets(commands, irradiance);
        }

        push = makePush(m_reflection, tiles);
        push.tileSize[0] = k_reflectionTile;
        push.tileSize[1] = k_reflectionTile;
        push.sourceColumns = k_relightColumns;
        push.sources[0] = m_graph->getTextureIndex(m_radiance);

        const std::array reflection{m_reflection, m_reflectionSky};

        if(beginTargets(commands, reflection, !m_hasLight))
        {
            drawTiles(commands, m_reflectionPipeline, push, m_relights.size());
            endTargets(commands, reflection);
        }

        m_hasLight = true;
    }

    ProbeRenderer::FillPush ProbeRenderer::makePush(graph::TargetHandle target, uint64_t tiles) const
    {
        const gpu::Extent2D extent = m_graph->getExtent(target);

        FillPush push;
        push.tiles = tiles;
        push.targetSize[0] = extent.width;
        push.targetSize[1] = extent.height;
        push.targetColumns = m_columns;
        push.targetBySlot = 1;
        push.detail = m_lightProbes.detail;
        return push;
    }

    void ProbeRenderer::drawTiles(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, const FillPush& push, size_t count) const
    {
        if(count == 0)
            return;

        commands.bindPipeline(pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(static_cast<uint32_t>(count) * 6);
    }

    bool ProbeRenderer::beginTargets(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets, bool clear) const
    {
        std::vector<gpu::ColorAttachment> colors;

        for(const graph::TargetHandle target : targets)
        {
            gpu::ColorAttachment& color = colors.emplace_back();
            color.texture = m_graph->getTexture(target);

            if(clear)
                color.clear = gpu::ClearColor{0.0f, 0.0f, 0.0f, 0.0f};
        }

        return commands.beginRendering(colors);
    }

    void ProbeRenderer::endTargets(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets) const
    {
        commands.endRendering();

        for(const graph::TargetHandle target : targets)
            commands.transition(m_graph->getTexture(target), gpu::TextureState::Sampled);
    }

    uint64_t ProbeRenderer::writeData(gpu::CommandList& commands) const
    {
        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(ProbeGpuData), 16);

        if(!memory.valid())
            return 0;

        ProbeGpuData data;

        if(m_active && m_hasLight)
        {
            const uint32_t probes = m_grids.getProbeCount();
            const gpu::FrameMemory placeMemory = commands.allocateFrameMemory(probes * sizeof(PlaceGpuData), 16);

            if(!placeMemory.valid())
                return 0;

            auto* place = static_cast<PlaceGpuData*>(placeMemory.data);

            for(const ProbeGrid& grid : m_grids.getGrids())
            {
                for(uint32_t slot = 0; slot < grid.getSlotCount(); ++slot)
                    *place++ = makePlace(grid.getOffset(slot) / grid.getSpacing(), grid.getFade(slot, m_time));

                const math::IVec3& count = grid.getCount();
                const math::IVec3& firstCell = grid.getFirstCell();

                GridGpuData& gridData = data.grids[data.gridCount];
                gridData.firstCell = firstCell;
                gridData.spacing = grid.getSpacing();
                gridData.count = count;
                gridData.firstProbe = data.gridCount * grid.getSlotCount();
                gridData.firstSlot = ((firstCell % count) + count) % count;

                ++data.gridCount;
            }

            data.irradianceTexture = m_graph->getTextureIndex(m_irradiance);
            data.skyVisibilityTexture = m_graph->getTextureIndex(m_skyVisibility);
            data.distanceTexture = m_graph->getTextureIndex(m_distance);
            data.irradianceTexel = getTexel(m_graph->getExtent(m_irradiance));
            data.distanceTexel = getTexel(m_graph->getExtent(m_distance));
            data.leakProtection = m_lightProbes.leakProtection;
            data.columnBits = static_cast<uint32_t>(std::countr_zero(m_columns));

            if(m_settings.reflections)
            {
                data.reflectionTexture = m_graph->getTextureIndex(m_reflection);
                data.reflectionSkyTexture = m_graph->getTextureIndex(m_reflectionSky);
                data.reflectionTexel = getTexel(m_graph->getExtent(m_reflection));
            }

            data.places = placeMemory.deviceAddress;
        }

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    void ProbeRenderer::drawProbes(gpu::CommandList& commands, const Camera& camera, uint64_t data) const
    {
        if(!m_active || !m_settings.showProbes || !m_hasLight || data == 0)
            return;

        const math::Mat4 view = camera.getViewMatrix();

        BallPush push;
        push.viewProjection = camera.getProjectionMatrix() * view;
        push.probes = data;
        push.exposure = camera.getExposureScale();
        push.radius = k_ballRadius;
        push.right = {view[0][0], view[1][0], view[2][0]};
        push.up = {view[0][1], view[1][1], view[2][1]};

        commands.bindPipeline(m_ballPipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(m_grids.getProbeCount() * 6);
    }
} //namespace vlx::engine
