#include "probe_renderer.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/gpu/stats.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <string_view>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;

        constexpr uint32_t k_facesX = 3;
        constexpr uint32_t k_facesY = 2;
        constexpr uint32_t k_lookColumns = 8;
        constexpr uint32_t k_relightColumns = 32;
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
        constexpr uint32_t k_maxCacheMegabytes = 16384;
        constexpr uint64_t k_megabyte = 1024 * 1024;

        constexpr float k_changeReach = 4.0f;
        constexpr size_t k_maxChanges = 64;

        constexpr float k_nearPlane = 0.02f;
        constexpr float k_viewDistance = 200.0f;
        constexpr float k_missDistance = 60000.0f;
        constexpr float k_distanceReach = 1.5f * 1.7320508f;
        constexpr float k_ballRadius = 0.1f;
        constexpr uint64_t k_reservedFrameMemory = 3 * 1024 * 1024;
        constexpr uint64_t k_maxLookCost = 40'000'000;
        constexpr uint64_t k_trianglesPerItem = 300;
        constexpr std::string_view k_lookZone = "Probe looks";
        constexpr double k_leastLookBudgetMs = 8.0;
        constexpr double k_lookBudgetShare = 1.0 / 3.0;
        constexpr double k_newMeasurementWeight = 0.1;
        constexpr float k_sunShadowMargin = 48.0f;
        constexpr float k_lightMargin = 16.0f;

        constexpr gpu::Format k_radianceFormat = gpu::Format::RGBA16Sfloat;
        constexpr gpu::Format k_distanceFormat = gpu::Format::RG16Sfloat;
        constexpr gpu::Format k_irradianceFormat = gpu::Format::RGBA16Sfloat;
        constexpr gpu::Format k_skyVisibilityFormat = gpu::Format::R8Unorm;

        const std::array<gpu::Format, 4> k_surfaceFormats
        {
            gpu::Format::RGBA8Srgb, gpu::Format::RG8Unorm, gpu::Format::R16Sfloat, gpu::Format::RG11B10Ufloat
        };

        constexpr uint32_t k_distanceSurface = 2;
        constexpr uint64_t k_surfaceBytes = 4 + 2 + 2 + 4;

        struct Face
        {
            math::Vec3 forward;
            math::Vec3 up;
        };

        const std::array<Face, k_facesX * k_facesY> k_faces
        {
            Face{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}}, Face{{-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
            Face{{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}, Face{{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
            Face{{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}}, Face{{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}}
        };

        struct GridGpuData
        {
            math::IVec3 firstCell{0};
            float spacing{1.0f};
            math::IVec3 count{0};
            uint32_t firstProbe{0};
            math::IVec3 firstSlot{0};
            uint32_t padding{0};
        };

        static_assert(offsetof(GridGpuData, count) == 16 && offsetof(GridGpuData, firstSlot) == 32 && sizeof(GridGpuData) == 48, "GridGpuData must match the shader ProbeGrid struct");

        struct ProbeGpuData
        {
            GridGpuData grids[ProbeGrids::k_maxGrids];
            uint32_t irradianceTexture{k_noTexture};
            uint32_t skyVisibilityTexture{k_noTexture};
            uint32_t distanceTexture{k_noTexture};
            uint32_t reflectionTexture{k_noTexture};
            math::Vec2 irradianceTexel{0.0f};
            math::Vec2 distanceTexel{0.0f};
            math::Vec2 reflectionTexel{0.0f};
            uint32_t reflectionSkyTexture{k_noTexture};
            uint32_t gridCount{0};
            float leakProtection{1.0f};
            uint32_t columnBits{0};
            uint64_t fades{0};
        };

        static_assert(offsetof(ProbeGpuData, irradianceTexture) == 96 && offsetof(ProbeGpuData, irradianceTexel) == 112 && offsetof(ProbeGpuData, reflectionSkyTexture) == 136 && offsetof(ProbeGpuData, leakProtection) == 144 && offsetof(ProbeGpuData, fades) == 152, "ProbeGpuData must match the shader ProbeData block");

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

    ProbeRenderer::ProbeRenderer(gpu::Device& device) : m_readback(device)
    {
        m_cache.setLimit(m_settings.cacheMegabytes * k_megabyte);
    }

    std::unique_ptr<ProbeRenderer> ProbeRenderer::create(gpu::Device& device, gpu::Format colorFormat, gpu::Format depthFormat)
    {
        static_assert(offsetof(FillPush, sources) == 40 && offsetof(FillPush, scene) == 64 && offsetof(FillPush, manyBounces) == 80, "FillPush must match the shader push block");
        static_assert(offsetof(TileGpuData, slot) == 16 && offsetof(TileGpuData, pictures) == 24 && offsetof(TileGpuData, hasGlow) == 32 && sizeof(TileGpuData) == 48, "TileGpuData must match the shader ProbeTile struct");

        auto renderer = std::unique_ptr<ProbeRenderer>(new ProbeRenderer(device));

        gpu::GraphicsPipelineDesc& look = renderer->m_lookPipelines.opaque;
        look = makeMeshPipeline();
        look.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/probe_look.frag.spv");
        look.colorFormat = k_surfaceFormats[0];
        look.extraColorFormats = {k_surfaceFormats[1], k_surfaceFormats[2], k_surfaceFormats[3]};
        look.depthFormat = graph::RenderGraph::k_depthFormat;
        look.cullMode = gpu::CullMode::None;

        renderer->m_lookPipelines.masked = look;
        renderer->m_lookPipelines.masked.constants = {{k_alphaMaskConstant, 1}};

        const std::vector<uint32_t> tileShader = gpu::loadSpirv(VLX_SHADER_DIR "/probe_tile.vert.spv");
        bool loaded = !look.vertexShader.empty() && !look.fragmentShader.empty() && !tileShader.empty();

        const auto makeTilePipeline = [&](const char* fragmentShader, gpu::Format format, std::vector<gpu::Format> extraFormats = {})
        {
            gpu::GraphicsPipelineDesc pipeline;
            pipeline.vertexShader = tileShader;
            pipeline.fragmentShader = gpu::loadSpirv(fragmentShader);
            pipeline.colorFormat = format;
            pipeline.extraColorFormats = std::move(extraFormats);
            pipeline.depthTest = false;
            pipeline.depthWrite = false;

            loaded = loaded && !pipeline.fragmentShader.empty();
            return pipeline;
        };

        renderer->m_storePipeline = makeTilePipeline(VLX_SHADER_DIR "/probe_store.frag.spv", look.colorFormat, look.extraColorFormats);
        renderer->m_restorePipeline = makeTilePipeline(VLX_SHADER_DIR "/probe_restore.frag.spv", look.colorFormat, look.extraColorFormats);
        renderer->m_distancePipeline = makeTilePipeline(VLX_SHADER_DIR "/probe_distance.frag.spv", k_distanceFormat);
        renderer->m_relightPipeline = makeTilePipeline(VLX_SHADER_DIR "/probe_relight.frag.spv", k_radianceFormat);
        renderer->m_irradiancePipeline = makeTilePipeline(VLX_SHADER_DIR "/probe_irradiance.frag.spv", k_irradianceFormat, {k_skyVisibilityFormat});
        renderer->m_irradiancePipeline.blendMode = gpu::BlendMode::Alpha;
        renderer->m_reflectionPipeline = makeTilePipeline(VLX_SHADER_DIR "/probe_reflection.frag.spv", k_radianceFormat, {k_skyVisibilityFormat});
        renderer->m_reflectionPipeline.blendMode = gpu::BlendMode::Alpha;

        gpu::GraphicsPipelineDesc& ball = renderer->m_ballPipeline;
        ball.vertexShader = gpu::loadSpirv(VLX_SHADER_DIR "/probe_ball.vert.spv");
        ball.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/probe_ball.frag.spv");
        ball.colorFormat = colorFormat;
        ball.depthFormat = depthFormat;

        if(!loaded || ball.vertexShader.empty() || ball.fragmentShader.empty())
            return nullptr;

        return renderer;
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
        {
            m_cache.clear();
            m_readback.clear();
        }

        if(newPictures || newArea)
        {
            m_filled = false;

            if(m_active)
                m_grids.reset(getProbeCount(m_settings, m_lightProbes.spacing), m_lightProbes.spacing, m_settings.coarseGrid);
            else
                m_grids.clear();
        }

        if(m_graph)
            resizeTargets();
    }

    bool ProbeRenderer::isActive() const
    {
        return m_active;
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
        return {std::min(columns, count) * k_facesX * m_lightProbes.detail, divideUp(count, columns) * k_facesY * m_lightProbes.detail};
    }

    void ProbeRenderer::resizeTargets()
    {
        gpu::Extent2D looks{1, 1};
        gpu::Extent2D relights{1, 1};
        gpu::Extent2D surfaces{1, 1};
        gpu::Extent2D distance{1, 1};
        gpu::Extent2D irradiance{1, 1};
        gpu::Extent2D reflection{1, 1};

        m_stats = {};

        if(m_active)
        {
            const uint32_t probes = m_grids.getProbeCount();
            const uint32_t relightCount = std::min(getRelightCount(), probes);

            const uint32_t squareColumns = std::max(static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<float>(probes) * k_facesY / k_facesX))), 1u);
            m_columns = std::bit_floor(squareColumns + squareColumns / 2);

            const uint32_t rows = divideUp(probes, m_columns);

            looks = getBlockExtent(k_lookColumns, std::min(m_settings.looksPerFrame, probes));
            relights = getBlockExtent(k_relightColumns, relightCount);
            surfaces = getBlockExtent(m_columns, probes);
            distance = {m_columns * k_distanceTile, rows * k_distanceTile};
            irradiance = {m_columns * k_irradianceTile, rows * k_irradianceTile};
            reflection = {m_columns * k_reflectionTile, rows * k_reflectionTile};

            m_stats.probes = probes;
            m_stats.memoryBytes = getTexels(surfaces) * k_surfaceBytes + getTexels(looks) * (k_surfaceBytes + 4) + getTexels(relights) * 8
                + getTexels(distance) * 4 + getTexels(irradiance) * 9 + getTexels(reflection) * 9;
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
    }

    bool ProbeRenderer::hasTargets() const
    {
        const auto exists = [this](graph::TargetHandle target) { return m_graph->getTexture(target).valid(); };

        return m_graph && std::all_of(m_lookTargets.begin(), m_lookTargets.end(), exists) && std::all_of(m_surfaces.begin(), m_surfaces.end(), exists)
            && exists(m_lookDepth) && exists(m_radiance) && exists(m_distance) && exists(m_irradiance) && exists(m_skyVisibility)
            && exists(m_reflection) && exists(m_reflectionSky);
    }

    void ProbeRenderer::update(const Camera& camera, std::span<const math::AABB> sceneChanges)
    {
        if(!m_active)
            return;

        m_time = getTime();
        forgetChanges(sceneChanges);
        m_grids.follow(camera.getPosition());
    }

    void ProbeRenderer::forgetChanges(std::span<const math::AABB> sceneChanges)
    {
        m_changes.clear();

        for(const math::AABB& bounds : sceneChanges)
        {
            const math::Vec3 reach(math::length(math::extents(bounds)) * k_changeReach + m_lightProbes.spacing);
            m_changes.push_back({bounds.min - reach, bounds.max + reach});
        }

        if(!m_changes.empty())
            m_changeTime = m_time;

        if(m_changes.size() > k_maxChanges)
        {
            for(const math::AABB& area : m_changes)
                m_changes.front() = math::merge(m_changes.front(), area);

            m_changes.resize(1);
        }

        for(const math::AABB& area : m_changes)
        {
            m_grids.markChanged(area);
            m_cache.forget(area);
            m_readback.forget(area);
        }
    }

    uint32_t ProbeRenderer::getRelightCount() const
    {
        return std::max(m_settings.relightsPerFrame, m_settings.looksPerFrame * 2);
    }

    uint32_t ProbeRenderer::getRestoreCount(const gpu::CommandList& commands) const
    {
        const uint64_t freeMemory = commands.getFreeFrameMemory();

        if(freeMemory <= k_reservedFrameMemory)
            return 0;

        const uint64_t pictureBytes = uint64_t(k_facesX) * k_facesY * m_lightProbes.detail * m_lightProbes.detail * k_surfaceBytes;
        const uint64_t fitting = (freeMemory - k_reservedFrameMemory) / 4 * 3 / pictureBytes;

        return std::min({static_cast<uint32_t>(fitting), k_maxRestores, getRelightCount() - m_settings.looksPerFrame});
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

    void ProbeRenderer::fill(gpu::CommandList& commands, const RenderScene& scene, const Camera& camera, uint64_t sceneData, GpuDrawList& drawList, uint64_t counter)
    {
        m_stats.looks = 0;
        m_stats.restores = 0;

        if(!m_active || sceneData == 0 || !hasTargets())
            return;

        m_readback.collect(m_cache);
        measureLooks(commands);

        const double freshTime = m_settings.restWhenStill ? m_changeTime : m_time;
        m_grids.choosePictures(m_settings.looksPerFrame, getRestoreCount(commands), camera.getPosition(), m_time, freshTime, m_cache, m_looks, m_restores);

        const uint32_t relightCount = getRelightCount();
        const size_t pictureCount = m_restores.size() + m_looks.size();
        const gpu::FrameMemory pictureTiles = commands.allocateFrameMemory(pictureCount * sizeof(TileGpuData), 16);
        const gpu::FrameMemory relightTiles = commands.allocateFrameMemory(relightCount * sizeof(TileGpuData), 16);

        if((pictureCount > 0 && !pictureTiles.valid()) || !relightTiles.valid())
            return;

        restore(commands, static_cast<TileGpuData*>(pictureTiles.data));
        look(commands, scene, drawList, counter);

        TileGpuData* lookTiles = static_cast<TileGpuData*>(pictureTiles.data) + m_restores.size();

        for(const uint32_t probe : m_looks)
        {
            *lookTiles++ = makeTile(probe);
            m_grids.markLooked(probe, m_time);
        }

        remember(commands, pictureTiles.deviceAddress);
        save(commands);

        m_grids.chooseRelights(relightCount, m_time, m_relights);

        TileGpuData* tiles = static_cast<TileGpuData*>(relightTiles.data);

        for(const uint32_t probe : m_relights)
        {
            TileGpuData& tile = *tiles++;
            tile = makeTile(probe);
            tile.blend = m_grids.relight(probe, m_time, m_lightProbes.reactionSpeed);
        }

        relight(commands, sceneData, relightTiles.deviceAddress);

        m_filled = m_filled || !m_looks.empty() || !m_restores.empty();
        m_stats.looks = static_cast<uint32_t>(m_looks.size());
        m_stats.restores = static_cast<uint32_t>(m_restores.size());
        m_stats.readyProbes = m_grids.getReadyCount();
        m_stats.cachedProbes = m_cache.getCount();
        m_stats.cacheBytes = m_cache.getMemoryBytes();
    }

    ProbeRenderer::TileGpuData ProbeRenderer::makeTile(uint32_t probe) const
    {
        TileGpuData tile;
        tile.position = m_grids.getPosition(probe);
        tile.slot = probe;
        tile.maxDistance = m_grids.getSpacing(probe) * k_distanceReach;
        return tile;
    }

    void ProbeRenderer::restore(gpu::CommandList& commands, TileGpuData* tiles)
    {
        const size_t wordsWithoutGlow = size_t(2) * k_facesX * k_facesY * m_lightProbes.detail * m_lightProbes.detail;
        size_t finished = 0;

        for(const uint32_t probe : m_restores)
        {
            const ProbeCache::Pictures* pictures = m_cache.use(m_grids.getCell(probe), m_time);

            if(!pictures)
                break;

            const gpu::FrameMemory memory = commands.allocateFrameMemory(pictures->words.size() * sizeof(uint32_t), 16);

            if(!memory.valid())
                break;

            std::memcpy(memory.data, pictures->words.data(), memory.size);

            TileGpuData tile = makeTile(probe);
            tile.pictures = memory.deviceAddress;
            tile.hasGlow = pictures->words.size() > wordsWithoutGlow ? 1 : 0;
            tiles[finished++] = tile;

            m_grids.markLooked(probe, pictures->lookTime);
        }

        m_restores.resize(finished);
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

    const LightBlockers& ProbeRenderer::countBlockers(const RenderScene& scene, uint32_t probe)
    {
        const math::Vec3 position = m_grids.getPosition(probe);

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
        uint64_t triangles = 0;
        uint64_t cost = 0;
        size_t count = 0;

        while(count < m_looks.size() && cost < k_maxLookCost)
        {
            const LightBlockers& blockers = countBlockers(scene, m_looks[count]);

            if(count > 0 && getExpectedMs(triangles + blockers.triangles) > m_lookBudgetMs)
                break;

            triangles += blockers.triangles;
            cost += blockers.triangles + blockers.items * k_trianglesPerItem;
            ++count;
        }

        m_looks.resize(count);
        return triangles;
    }

    void ProbeRenderer::look(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, uint64_t counter)
    {
        if(m_looks.empty())
            return;

        const uint64_t triangles = limitLooks(scene);
        const gpu::GpuZone zone(commands, k_lookZone, triangles);
        const size_t looksPerCull = drawList.getMaxViews(scene) / k_faces.size();
        size_t finished = 0;

        while(finished < m_looks.size())
        {
            const size_t count = std::min(looksPerCull, m_looks.size() - finished);

            if(!lookFrom(commands, scene, drawList, counter, finished, count))
                break;

            finished += count;
        }

        m_looks.resize(finished);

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

        const gpu::FrameMemory positionMemory = commands.allocateFrameMemory(count * sizeof(math::Vec4), 16);

        if(!positionMemory.valid())
            return false;

        const math::Mat4 projection = math::perspective(math::radians(90.0f), 1.0f, k_nearPlane, k_viewDistance);
        auto* positions = static_cast<math::Vec4*>(positionMemory.data);

        drawList.clear();
        m_lookMatrices.clear();

        for(size_t look = 0; look < count; ++look)
        {
            const math::Vec3 position = m_grids.getPosition(m_looks[firstLook + look]);
            positions[look] = math::Vec4(position, 0.0f);

            for(const Face& face : k_faces)
            {
                const math::Mat4& matrix = m_lookMatrices.emplace_back(projection * math::lookAt(position, position + face.forward, face.up));
                drawList.addView(math::makeFrustum(matrix), getDetailLimit(position), DrawFilter::LightBlockers, counter);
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
            const uint32_t look = view / static_cast<uint32_t>(k_faces.size());
            const uint32_t face = view % static_cast<uint32_t>(k_faces.size());
            const uint32_t tile = static_cast<uint32_t>(firstLook) + look;

            gpu::Rect2D rect;
            rect.x = static_cast<int32_t>(((tile % k_lookColumns) * k_facesX + face % k_facesX) * m_lightProbes.detail);
            rect.y = static_cast<int32_t>(((tile / k_lookColumns) * k_facesY + face / k_facesX) * m_lightProbes.detail);
            rect.width = m_lightProbes.detail;
            rect.height = m_lightProbes.detail;

            commands.setViewport(rect);
            commands.setScissor(rect);
            drawList.record(commands, scene, view, m_lookMatrices[view], m_lookPipelines, positionMemory.deviceAddress + look * sizeof(math::Vec4));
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
        push.tileSize[0] = k_facesX * m_lightProbes.detail;
        push.tileSize[1] = k_facesY * m_lightProbes.detail;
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

    void ProbeRenderer::save(gpu::CommandList& commands)
    {
        if(m_settings.cacheMegabytes == 0 || m_looks.empty())
            return;

        const gpu::GpuZone zone(commands, "Probe save");

        std::array<gpu::TextureHandle, k_surfaceCount> surfaces;

        for(uint32_t i = 0; i < k_surfaceCount; ++i)
            surfaces[i] = m_graph->getTexture(m_lookTargets[i]);

        m_savedLooks.clear();

        for(const uint32_t probe : m_looks)
            m_savedLooks.push_back({m_grids.getCell(probe), m_grids.getPosition(probe), m_time});

        ProbeReadback::Layout layout;
        layout.extent = m_graph->getExtent(m_lookTargets[0]);
        layout.tile = {k_facesX * m_lightProbes.detail, k_facesY * m_lightProbes.detail};
        layout.columns = k_lookColumns;

        m_readback.save(commands, surfaces, layout, m_savedLooks);
    }

    void ProbeRenderer::relight(gpu::CommandList& commands, uint64_t sceneData, uint64_t tiles)
    {
        if(m_relights.empty())
            return;

        const gpu::GpuZone zone(commands, "Probe relight");

        FillPush push = makePush(m_radiance, tiles);
        push.tileSize[0] = k_facesX * m_lightProbes.detail;
        push.tileSize[1] = k_facesY * m_lightProbes.detail;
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

        if(beginTargets(commands, irradiance, !m_filled))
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

        if(beginTargets(commands, reflection, !m_filled))
        {
            drawTiles(commands, m_reflectionPipeline, push, m_relights.size());
            endTargets(commands, reflection);
        }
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

        if(m_active && m_filled)
        {
            const uint32_t probes = m_grids.getProbeCount();
            const gpu::FrameMemory fadeMemory = commands.allocateFrameMemory(probes * sizeof(float), 16);

            if(!fadeMemory.valid())
                return 0;

            for(uint32_t i = 0; i < probes; ++i)
                static_cast<float*>(fadeMemory.data)[i] = m_grids.getFade(i, m_time);

            for(const ProbeGrid& grid : m_grids.getGrids())
            {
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

            data.fades = fadeMemory.deviceAddress;
        }

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    void ProbeRenderer::drawProbes(gpu::CommandList& commands, const Camera& camera, uint64_t data) const
    {
        if(!m_active || !m_settings.showProbes || !m_filled || data == 0)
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
