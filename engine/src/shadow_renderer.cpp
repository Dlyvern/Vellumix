#include "shadow_renderer.hpp"

#include "sun_projection.hpp"

#include "vellumix/gpu/shader_file.hpp"
#include "vellumix/graph/render_graph.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;
        constexpr uint32_t k_minResolution = 256;
        constexpr uint32_t k_maxResolution = 4096;
        constexpr uint32_t k_minLocalResolution = 128;
        constexpr uint32_t k_maxLocalResolution = 2048;
        constexpr float k_localNearPlane = 0.05f;
        constexpr float k_cascadeBlend = 0.1f;
        constexpr float k_farthestSunBlocker = 200.0f;
        constexpr float k_widestSunRadiusShare = 0.125f;

        const std::array<math::Vec3, 6> k_cubeDirections
        {
            math::Vec3(1.0f, 0.0f, 0.0f), math::Vec3(-1.0f, 0.0f, 0.0f),
            math::Vec3(0.0f, 1.0f, 0.0f), math::Vec3(0.0f, -1.0f, 0.0f),
            math::Vec3(0.0f, 0.0f, 1.0f), math::Vec3(0.0f, 0.0f, -1.0f)
        };

        struct ShadowGpuData
        {
            uint32_t sunTexture{k_noTexture};
            float sunTexelSize{0.0f};
            float normalBias{0.0f};
            float filterRadius{1.0f};
            math::Vec4 cascadeSplits{0.0f};
            math::Vec4 cascadeTexelSizes{0.0f};
            std::array<math::Mat4, ShadowRenderer::k_cascadeCount> cascadeMatrices{};
            uint32_t localTexture{k_noTexture};
            float localTexelSize{0.0f};
            math::Vec2 localTileScale{0.0f};
            uint64_t localTiles{0};
            uint32_t wideSunTexture{k_noTexture};
            float wideSunTexelSize{0.0f};
            math::Mat4 wideSunMatrix{1.0f};
            math::Vec4 cascadeRanges{1.0f};
            math::Vec4 cascadeNearBlockers{0.0f};
            math::Vec4 cascadeWidestRadii{0.0f};
            float sunTangent{0.0f};
            uint32_t fogSunTexture{k_noTexture};
            float fogSunRadius{0.0f};
            float padding{0.0f};
            math::Mat4 fogSunMatrix{1.0f};
        };

        static_assert(offsetof(ShadowGpuData, cascadeSplits) == 16 && offsetof(ShadowGpuData, cascadeMatrices) == 48 && offsetof(ShadowGpuData, localTexture) == 304 && offsetof(ShadowGpuData, localTiles) == 320 && offsetof(ShadowGpuData, wideSunMatrix) == 336 && offsetof(ShadowGpuData, cascadeRanges) == 400 && offsetof(ShadowGpuData, sunTangent) == 448 && offsetof(ShadowGpuData, fogSunMatrix) == 464, "ShadowGpuData must match the shader ShadowData block");

        struct ShadowTileGpuData
        {
            math::Mat4 matrix;
            math::Vec2 atlasOffset{0.0f};
            float texelPerMetre{0.0f};
            float padding{0.0f};
        };

        static_assert(sizeof(ShadowTileGpuData) == 80, "ShadowTileGpuData must match the shader ShadowTile struct");

        math::AABB makeLightConeBounds(const math::Mat4& lightView, float extent, float range)
        {
            const math::Mat4 world = math::inverse(lightView);
            const math::Vec3 tip(world[3]);
            math::AABB bounds{tip, tip};

            for(const float x : {-1.0f, 1.0f})
            {
                for(const float y : {-1.0f, 1.0f})
                {
                    const math::Vec3 corner(world * math::Vec4(x * extent * range, y * extent * range, -range, 1.0f));
                    bounds = math::merge(bounds, {corner, corner});
                }
            }

            return bounds;
        }
    } //namespace

    std::unique_ptr<ShadowRenderer> ShadowRenderer::create(gpu::Device& device)
    {
        MeshPipelines pipelines;
        pipelines.opaque = makeMeshPipeline();
        pipelines.opaque.depthFormat = graph::RenderGraph::k_depthFormat;
        pipelines.opaque.depthClamp = true;
        pipelines.opaque.depthBiasConstant = 1.0f;
        pipelines.opaque.depthBiasSlope = 1.5f;

        pipelines.masked = pipelines.opaque;
        pipelines.masked.fragmentShader = gpu::loadSpirv(VLX_SHADER_DIR "/shadow_masked.frag.spv");

        if(pipelines.opaque.vertexShader.empty() || pipelines.masked.fragmentShader.empty())
            return nullptr;

        auto renderer = std::unique_ptr<ShadowRenderer>(new ShadowRenderer());
        renderer->m_receivers = ShadowReceivers::create(device);

        if(!renderer->m_receivers)
            return nullptr;

        renderer->m_localPipelines = pipelines;
        renderer->m_localPipelines.opaque.depthClamp = false;
        renderer->m_localPipelines.masked.depthClamp = false;
        renderer->m_localPipelines.addSwaying();
        renderer->m_sunPipelines = std::move(pipelines);
        renderer->m_sunPipelines.addSwaying();
        return renderer;
    }

    void ShadowRenderer::createTargets(graph::RenderGraph& graph)
    {
        m_graph = &graph;

        const uint32_t sunSize = getSunAtlasSize();
        m_sunAtlas = graph.createTarget({"Sun shadows", graph::RenderGraph::k_depthFormat, {sunSize, sunSize}});
        m_localAtlas = graph.createTarget({"Local shadows", graph::RenderGraph::k_depthFormat, getLocalAtlasExtent()});
        m_wideSun.createTarget(graph);
        m_windySun.createTarget(graph);
    }

    graph::TargetHandle ShadowRenderer::getSunAtlas() const
    {
        return m_sunAtlas;
    }

    graph::TargetHandle ShadowRenderer::getLocalAtlas() const
    {
        return m_localAtlas;
    }

    std::array<graph::TargetHandle, 2> ShadowRenderer::getWideSunMaps() const
    {
        return {m_wideSun.getTarget(), m_windySun.getTarget()};
    }

    void ShadowRenderer::setSettings(const ShadowSettings& settings)
    {
        if(settings.detail != m_settings.detail)
        {
            forgetTiles();
            forgetWideSun();
        }

        m_settings = settings;
        m_settings.resolution = std::clamp(settings.resolution, k_minResolution, k_maxResolution);
        m_settings.distance = std::max(settings.distance, 1.0f);
        m_settings.splitLambda = std::clamp(settings.splitLambda, 0.0f, 1.0f);
        m_settings.normalBias = std::max(settings.normalBias, 0.0f);
        m_settings.filterRadius = std::max(settings.filterRadius, 0.0f);
        m_settings.localResolution = std::clamp(settings.localResolution, k_minLocalResolution, k_maxLocalResolution);
        m_localAtlasNeeded = m_localAtlasNeeded && settings.localLights;

        if(!m_graph)
            return;

        const uint32_t sunSize = getSunAtlasSize();
        m_graph->resizeTarget(m_sunAtlas, {sunSize, sunSize});
        m_graph->resizeTarget(m_localAtlas, getLocalAtlasExtent());
    }

    const ShadowSettings& ShadowRenderer::getSettings() const
    {
        return m_settings;
    }

    const ShadowRenderer::Stats& ShadowRenderer::getStats() const
    {
        return m_stats;
    }

    uint32_t ShadowRenderer::getSunAtlasSize() const
    {
        return m_settings.enabled ? m_settings.resolution * 2 : 1;
    }

    gpu::Extent2D ShadowRenderer::getLocalAtlasExtent() const
    {
        if(!m_localAtlasNeeded)
            return {1, 1};

        return {m_settings.localResolution * k_localTilesX, m_settings.localResolution * k_localTilesY};
    }

    float ShadowRenderer::getNormalBias() const
    {
        return m_settings.normalBias * std::max(1.5f * m_settings.filterRadius - 0.5f, 1.0f);
    }

    bool ShadowRenderer::hasSoftSun() const
    {
        return m_softSunActive;
    }

    bool ShadowRenderer::hasFogSun() const
    {
        return getFogSun().isActive();
    }

    const WideSunShadow& ShadowRenderer::getFogSun() const
    {
        return m_windySun.isActive() ? m_windySun : m_wideSun;
    }

    ShadowRenderer::TileRange ShadowRenderer::getTiles(size_t light) const
    {
        return light < m_lightTiles.size() ? m_lightTiles[light] : TileRange{};
    }

    bool ShadowRenderer::keepsShadows() const
    {
        return m_wideSun.isKept() || m_windySun.isKept() || std::ranges::any_of(m_slots, [](const TileSlot& slot) { return slot.shadow.isDrawn(); });
    }

    void ShadowRenderer::markChanged(const RenderScene& scene, std::span<const math::AABB> sceneChanges)
    {
        if(scene.getPlantRevision() != m_plantRevision)
        {
            forgetTiles();
            forgetWideSun();
            m_plantRevision = scene.getPlantRevision();
        }

        if(sceneChanges.empty())
            return;

        for(TileSlot& slot : m_slots)
        {
            const bool isTouched = slot.shadow.isDrawn() && std::ranges::any_of(sceneChanges, [area = math::makeFrustum(slot.matrix)](const math::AABB& bounds) { return math::intersects(area, bounds); });

            if(isTouched)
                slot.shadow.forget();
        }

        m_wideSun.markChanged(sceneChanges);
        m_windySun.markChanged(sceneChanges);
    }

    void ShadowRenderer::forgetTiles()
    {
        for(TileSlot& slot : m_slots)
            slot.shadow.forget();
    }

    void ShadowRenderer::forgetWideSun()
    {
        m_wideSun.forget();
        m_windySun.forget();
    }

    uint32_t ShadowRenderer::getWindInterval() const
    {
        switch(m_settings.windQuality)
        {
            case WindShadowQuality::Low: return 4;
            case WindShadowQuality::Medium: return 2;
            case WindShadowQuality::High: return 1;
        }

        return 1;
    }

    void ShadowRenderer::update(const Camera& camera, const RenderSun& sun, std::span<const RenderLight> lights, size_t visibleLights, const WideSunNeed& wideSun)
    {
        ++m_frame;
        m_stats = {};
        m_receiversFound = false;
        m_sunActive =m_settings.enabled && sun.castShadow && m_graph && m_graph->getTexture(m_sunAtlas).valid();
        m_softSunActive = m_sunActive && m_settings.softSun && camera.getProjectionMode() == Camera::ProjectionMode::Perspective;
        m_sunTangent = std::tan(math::radians(sun.diskSize) * 0.5f);

        if(m_sunActive)
            updateCascades(camera, sun.direction);

        updateWideSun(camera, sun, wideSun);
        assignTiles(camera, lights, visibleLights);
    }

    void ShadowRenderer::updateWideSun(const Camera& camera, const RenderSun& sun, const WideSunNeed& need)
    {
        const float fogRadius = m_settings.enabled ? need.fogRadius : 0.0f;
        const float probeRadius = m_settings.enabled ? need.probeRadius : 0.0f;

        m_wideSun.update(camera, sun, need.plantsMove ? probeRadius : std::max(probeRadius, fogRadius), getWindInterval());
        m_windySun.update(camera, sun, need.plantsMove ? fogRadius : 0.0f, getWindInterval());
    }

    void ShadowRenderer::assignTiles(const Camera& camera, std::span<const RenderLight> lights, size_t visibleLights)
    {
        m_tiles.clear();
        m_lightTiles.assign(lights.size(), {});
        m_ranking.clear();

        if(!m_settings.localLights || !m_graph)
        {
            forgetTiles();
            return;
        }

        for(uint32_t i = 0; i < lights.size(); ++i)
        {
            if(lights[i].castShadow && lights[i].intensity != math::Vec3(0.0f))
                m_ranking.push_back(i);
        }

        m_stats.shadowCastingLights = static_cast<uint32_t>(m_ranking.size());

        if(m_ranking.empty())
            return;

        if(!m_localAtlasNeeded)
        {
            m_localAtlasNeeded = true;
            m_graph->resizeTarget(m_localAtlas, getLocalAtlasExtent());
        }

        const gpu::TextureHandle atlas = m_graph->getTexture(m_localAtlas);

        if(atlas != m_drawnAtlas)
        {
            forgetTiles();
            m_drawnAtlas = atlas;
        }

        if(!atlas.valid())
            return;

        const auto getImportance = [&](uint32_t index)
        {
            return lights[index].range / std::max(math::length(lights[index].position - camera.getPosition()), 0.01f);
        };

        std::stable_sort(m_ranking.begin(), m_ranking.end(), [&](uint32_t a, uint32_t b)
        {
            const bool visibleA = a < visibleLights;
            const bool visibleB = b < visibleLights;

            return visibleA != visibleB ? visibleA : getImportance(a) > getImportance(b);
        });

        const math::Frustum view = math::makeFrustum(camera.getProjectionMatrix() * camera.getViewMatrix());

        for(const uint32_t index : m_ranking)
        {
            const RenderLight& light = lights[index];
            const uint32_t tileCount = light.type == LightType::Point ? static_cast<uint32_t>(k_cubeDirections.size()) : 1;

            if(m_tiles.size() + tileCount > k_localTileCount)
                continue;

            m_lightTiles[index] = {static_cast<uint32_t>(m_tiles.size()), tileCount};
            ++m_stats.shadowedLights;

            if(light.type == LightType::Spot)
            {
                addTile(light, 0, light.direction, light.outerAngle, view);
                continue;
            }

            for(uint32_t face = 0; face < k_cubeDirections.size(); ++face)
                addTile(light, face, k_cubeDirections[face], math::radians(45.0f), view);
        }

        assignSlots();
    }

    void ShadowRenderer::assignSlots()
    {
        const auto findSlot = [this](const TileKey& key)
        {
            return std::find_if(m_slots.begin(), m_slots.end(), [&](const TileSlot& slot) { return slot.key == key; });
        };

        for(const Tile& tile : m_tiles)
        {
            const auto slot = findSlot(tile.key);

            if(slot != m_slots.end())
                slot->lastUsed = m_frame;
        }

        for(Tile& tile : m_tiles)
        {
            auto slot = findSlot(tile.key);

            if(slot == m_slots.end())
            {
                slot = std::min_element(m_slots.begin(), m_slots.end(), [](const TileSlot& a, const TileSlot& b) { return a.lastUsed < b.lastUsed; });
                slot->key = tile.key;
                slot->lastUsed = m_frame;
                slot->shadow.forget();
            }

            if(slot->matrix != tile.matrix)
            {
                slot->matrix = tile.matrix;
                slot->shadow.forget();
            }

            tile.slot = static_cast<uint32_t>(slot - m_slots.begin());
        }
    }

    bool ShadowRenderer::isOutdated(const Tile& tile, const RenderScene& scene)
    {
        if(!tile.needed)
            return false;

        KeptShadow& shadow = m_slots[tile.slot].shadow;
        const bool isItsTurn = (m_frame + tile.slot) % getWindInterval() == 0;

        return !shadow.isDrawn() || (isItsTurn && shadow.hasOutdatedPlants(scene, math::makeFrustum(tile.matrix)));
    }

    gpu::Rect2D ShadowRenderer::getLocalRect(uint32_t slot) const
    {
        const uint32_t resolution = m_settings.localResolution;

        gpu::Rect2D rect;
        rect.x = static_cast<int32_t>((slot % k_localTilesX) * resolution);
        rect.y = static_cast<int32_t>((slot / k_localTilesX) * resolution);
        rect.width = resolution;
        rect.height = resolution;
        return rect;
    }

    void ShadowRenderer::addTile(const RenderLight& light, uint32_t face, const math::Vec3& direction, float halfAngle, const math::Frustum& view)
    {
        const float resolution = static_cast<float>(m_settings.localResolution);
        const float border = std::min(m_settings.filterRadius + getNormalBias() + 1.0f, resolution * 0.25f);
        const float extent = std::tan(halfAngle) / (1.0f - 2.0f * border / resolution);
        const float nearPlane = std::min(k_localNearPlane, light.range * 0.5f);

        const math::Mat4 lightView = math::lookAt(light.position, light.position + direction, getUpFor(direction));
        const math::Mat4 projection = math::perspective(2.0f * std::atan(extent), 1.0f, nearPlane, light.range);

        Tile& tile = m_tiles.emplace_back();
        tile.key = {light.entity, light.type, face};
        tile.matrix = projection * lightView;
        tile.position = light.position;
        tile.texelPerMetre = 2.0f * extent / resolution;
        tile.needed = light.nearProbes || math::intersects(view, makeLightConeBounds(lightView, extent, light.range));
    }

    void ShadowRenderer::findReceivers(gpu::CommandList& commands, const Camera& camera, const SceneDepth& depth, uint64_t shadowData)
    {
        if(m_sunActive)
            m_receiversFound = m_receivers->find(commands, camera, depth, shadowData, m_settings.resolution, k_cascadeCount);
    }

    void ShadowRenderer::addSunViews(GpuDrawList& drawList, const DrawCounters& counters, const RenderScene& scene)
    {
        const math::Vec4 eye(scene.getSun().direction, 0.0f);

        if(m_sunActive)
        {
            for(uint32_t cascade = 0; cascade < k_cascadeCount; ++cascade)
            {
                const std::array<math::Frustum, 2> frustums{makeSunFrustum(m_cascadeMatrices[cascade]), m_cascadeCasterFrustums[cascade]};
                const DetailLimit detail{.error = m_cascadeTexelSizes[cascade]};
                m_cascadeViews[cascade] = drawList.addView(frustums, detail.at(m_settings.detail), DrawFilter::LightBlockers, counters.getAddress(DrawGroup::SunShadows), eye);

                if(m_receiversFound)
                    drawList.setReceivers(m_cascadeViews[cascade], m_receivers->getMap(cascade, m_cascadeMatrices[cascade], m_cascadeWidestRadii[cascade]));
            }
        }

        m_wideSun.addViews(drawList, counters, scene, m_settings.detail);
        m_windySun.addViews(drawList, counters, scene, m_settings.detail);
    }

    void ShadowRenderer::renderSun(gpu::CommandList& commands, const RenderScene& scene, const GpuDrawList& drawList)
    {
        if(!m_sunActive)
            return;

        const uint32_t resolution = m_settings.resolution;

        for(uint32_t cascade = 0; cascade < k_cascadeCount; ++cascade)
        {
            gpu::Rect2D rect;
            rect.x = static_cast<int32_t>((cascade % 2) * resolution);
            rect.y = static_cast<int32_t>((cascade / 2) * resolution);
            rect.width = resolution;
            rect.height = resolution;

            commands.setViewport(rect);
            commands.setScissor(rect);
            drawList.record(commands, scene, m_cascadeViews[cascade], m_cascadeMatrices[cascade], m_sunPipelines);
        }
    }

    void ShadowRenderer::renderWideSun(gpu::CommandList& commands, const RenderScene& scene, const GpuDrawList& drawList)
    {
        m_wideSun.render(commands, scene, drawList, m_sunPipelines);
        m_windySun.render(commands, scene, drawList, m_sunPipelines);
    }

    void ShadowRenderer::renderLocal(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, const DrawCounters& counters)
    {
        m_outdatedTiles.clear();
        std::copy_if(m_tiles.begin(), m_tiles.end(), std::back_inserter(m_outdatedTiles), [&](const Tile& tile) { return isOutdated(tile, scene); });

        std::span<const Tile> waiting(m_outdatedTiles);

        while(!waiting.empty())
        {
            const size_t count = std::min<size_t>(waiting.size(), drawList.getMaxViews(scene));

            if(!renderTiles(commands, scene, drawList, waiting.first(count), counters.getAddress(DrawGroup::LocalShadows)))
                return;

            waiting = waiting.subspan(count);
        }
    }

    bool ShadowRenderer::renderTiles(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, std::span<const Tile> tiles, uint64_t counter)
    {
        drawList.clear();

        for(const Tile& tile : tiles)
        {
            const math::Vec4 eye(tile.position, 1.0f);
            const DetailLimit detail{.viewer = tile.position, .errorPerMetre = tile.texelPerMetre};
            drawList.addView(math::makeFrustum(tile.matrix), detail.at(m_settings.detail), DrawFilter::LightBlockers, counter, eye);
        }

        if(!drawList.cull(commands, scene))
            return false;

        gpu::DepthAttachment atlas;
        atlas.texture = m_graph->getTexture(m_localAtlas);
        atlas.store = true;
        atlas.keep = true;

        if(!commands.beginRendering(std::span<const gpu::ColorAttachment>{}, atlas))
            return false;

        for(uint32_t i = 0; i < tiles.size(); ++i)
        {
            const gpu::Rect2D rect = getLocalRect(tiles[i].slot);

            commands.setViewport(rect);
            commands.setScissor(rect);
            commands.clearDepth(rect);

            const bool succeeded = drawList.record(commands, scene, i, tiles[i].matrix, m_localPipelines);
            m_slots[tiles[i].slot].shadow.finishDrawing(succeeded, scene.getWindRevision());
            ++m_stats.redrawnTiles;
        }

        commands.endRendering();
        return true;
    }

    uint64_t ShadowRenderer::writeData(gpu::CommandList& commands) const
    {
        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(ShadowGpuData), 16);

        if(!memory.valid())
            return 0;

        ShadowGpuData data;
        data.normalBias = getNormalBias();
        data.filterRadius = m_settings.filterRadius;

        if(m_sunActive)
        {
            data.sunTexture = m_graph->getTextureIndex(m_sunAtlas);
            data.sunTexelSize = 1.0f / static_cast<float>(m_settings.resolution * 2);
            data.cascadeSplits = m_cascadeSplits;
            data.cascadeTexelSizes = m_cascadeTexelSizes;
            data.cascadeMatrices = m_cascadeMatrices;
            data.cascadeRanges = m_cascadeRanges;
        }

        if(m_softSunActive)
        {
            data.cascadeNearBlockers = m_cascadeTexelSizes * (m_settings.filterRadius + 0.5f) / (m_cascadeRanges * m_sunTangent);
            data.cascadeWidestRadii = m_cascadeWidestRadii;
            data.sunTangent = m_sunTangent;
        }

        if(m_wideSun.isActive())
        {
            data.wideSunTexture = m_wideSun.getTextureIndex();
            data.wideSunTexelSize = m_wideSun.getTexelSize();
            data.wideSunMatrix = m_wideSun.getMatrix();
        }

        if(hasFogSun())
        {
            data.fogSunTexture = getFogSun().getTextureIndex();
            data.fogSunRadius = getFogSun().getRadius();
            data.fogSunMatrix = getFogSun().getMatrix();
        }

        if(!m_tiles.empty())
        {
            const gpu::FrameMemory tileMemory = commands.allocateFrameMemory(m_tiles.size() * sizeof(ShadowTileGpuData), 16);

            if(!tileMemory.valid())
                return 0;

            auto* tiles = static_cast<ShadowTileGpuData*>(tileMemory.data);

            data.localTexture = m_graph->getTextureIndex(m_localAtlas);
            data.localTexelSize = 1.0f / static_cast<float>(m_settings.localResolution);
            data.localTileScale = {1.0f / static_cast<float>(k_localTilesX), 1.0f / static_cast<float>(k_localTilesY)};
            data.localTiles = tileMemory.deviceAddress;

            for(uint32_t i = 0; i < m_tiles.size(); ++i)
            {
                ShadowTileGpuData tile;
                const uint32_t slot = m_tiles[i].slot;

                tile.matrix = m_tiles[i].matrix;
                tile.atlasOffset = math::Vec2(static_cast<float>(slot % k_localTilesX), static_cast<float>(slot / k_localTilesX)) * data.localTileScale;
                tile.texelPerMetre = m_tiles[i].texelPerMetre;
                tiles[i] = tile;
            }
        }

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    void ShadowRenderer::updateCascades(const Camera& camera, const math::Vec3& sunDirection)
    {
        const float nearPlane = camera.getNear();
        const float farPlane = std::max(std::min(m_settings.distance, camera.getFar()), nearPlane + 0.1f);
        const float tanHalfFov = std::tan(math::radians(camera.getFOV()) * 0.5f);
        const float aspect = camera.getAspect();
        const float cornerSlopeSquared = tanHalfFov * tanHalfFov * (1.0f + aspect * aspect);
        const float lambda = m_settings.splitLambda;
        const float texelsPerUnit = static_cast<float>(m_settings.resolution) * 0.5f;
        const float paddingTexels = getNormalBias() + 2.0f * (m_settings.filterRadius + 1.0f);
        const float extraRange = m_softSunActive ? k_farthestSunBlocker : 0.0f;
        const bool orthographic = camera.getProjectionMode() == Camera::ProjectionMode::Orthographic;
        const float orthographicHalfHeight = camera.getOrthographicSize() * 0.5f;
        const float orthographicHalfWidth = orthographicHalfHeight * aspect;
        const float orthographicCrossSquared = orthographicHalfHeight * orthographicHalfHeight + orthographicHalfWidth * orthographicHalfWidth;

        float splitNear = nearPlane;

        for(uint32_t cascade = 0; cascade < k_cascadeCount; ++cascade)
        {
            const float p = static_cast<float>(cascade + 1) / static_cast<float>(k_cascadeCount);
            const float logSplit = nearPlane * std::pow(farPlane / nearPlane, p);
            const float uniformSplit = nearPlane + (farPlane - nearPlane) * p;
            const float splitFar = lambda * logSplit + (1.0f - lambda) * uniformSplit;

            float centerDistance = 0.5f * (splitNear + splitFar) * (1.0f + cornerSlopeSquared);
            float radius = 0.0f;

            if(orthographic)
            {
                const float halfDepth = 0.5f * (splitFar - splitNear);
                centerDistance = 0.5f * (splitNear + splitFar);
                radius = std::sqrt(halfDepth * halfDepth + orthographicCrossSquared);
            }
            else if(centerDistance >= splitFar)
            {
                centerDistance = splitFar;
                radius = splitFar * std::sqrt(cornerSlopeSquared);
            }
            else
            {
                const float along = splitFar - centerDistance;
                radius = std::sqrt(along * along + splitFar * splitFar * cornerSlopeSquared);
            }

            radius = std::ceil(radius * 16.0f) / 16.0f;

            const math::Vec3 center = camera.getPosition() + camera.getForward() * centerDistance;

            const float texelSize = radius / texelsPerUnit;
            const float widestRadius = std::min(extraRange * m_sunTangent / texelSize, static_cast<float>(m_settings.resolution) * k_widestSunRadiusShare);

            m_cascadeMatrices[cascade] = makeSunMatrix(center, radius, sunDirection, m_settings.resolution, extraRange);
            m_cascadeSplits[cascade] = splitFar;
            m_cascadeTexelSizes[cascade] = texelSize;
            m_cascadeRanges[cascade] = radius * 2.0f + extraRange;
            m_cascadeWidestRadii[cascade] = widestRadius;
            m_cascadeCasterFrustums[cascade] = makeCasterFrustum(makeCascadeSlice(camera, cascade), sunDirection, (paddingTexels + widestRadius) * texelSize);

            splitNear = splitFar;
        }
    }

    math::Frustum ShadowRenderer::makeCascadeSlice(const Camera& camera, uint32_t cascade) const
    {
        float sliceNear = camera.getNear();

        if(cascade > 0)
        {
            const float previousNear = cascade > 1 ? m_cascadeSplits[cascade - 2] : 0.0f;
            const float previousFar = m_cascadeSplits[cascade - 1];
            const float blendStart = previousFar - (previousFar - previousNear) * k_cascadeBlend;

            sliceNear = std::max(blendStart, camera.getNear());
        }

        Camera slice = camera;
        slice.setNear(sliceNear);
        slice.setFar(m_cascadeSplits[cascade]);

        return math::makeFrustum(slice.getProjectionMatrix() * slice.getViewMatrix());
    }
} //namespace vlx::engine
