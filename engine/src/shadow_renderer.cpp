#include "shadow_renderer.hpp"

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
        constexpr uint32_t k_wideSunResolution = 2048;
        constexpr float k_cascadeBlend = 0.1f;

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
        };

        static_assert(offsetof(ShadowGpuData, cascadeSplits) == 16 && offsetof(ShadowGpuData, cascadeMatrices) == 48 && offsetof(ShadowGpuData, localTexture) == 304 && offsetof(ShadowGpuData, localTiles) == 320 && offsetof(ShadowGpuData, wideSunMatrix) == 336,"ShadowGpuData must match the shader ShadowData block");

        struct ShadowTileGpuData
        {
            math::Mat4 matrix;
            math::Vec2 atlasOffset{0.0f};
            float texelPerMetre{0.0f};
            float padding{0.0f};
        };

        static_assert(sizeof(ShadowTileGpuData) == 80, "ShadowTileGpuData must match the shader ShadowTile struct");

        math::Vec3 getUpFor(const math::Vec3& direction)
        {
            return std::abs(direction.y) > 0.99f ? math::Vec3(0.0f, 0.0f, 1.0f) : math::Vec3(0.0f, 1.0f, 0.0f);
        }

        math::Mat4 makeSunMatrix(const math::Vec3& center, float radius, const math::Vec3& sunDirection, uint32_t resolution)
        {
            const float texelsPerUnit = static_cast<float>(resolution) * 0.5f;
            const math::Mat4 view = math::lookAt(center + sunDirection * radius, center, getUpFor(sunDirection));
            math::Mat4 projection = math::ortho(-radius, radius, -radius, radius, 0.0f, radius * 2.0f);

            const math::Vec4 origin = projection * view * math::Vec4(0.0f, 0.0f, 0.0f, 1.0f);
            projection[3][0] += std::round(origin.x * texelsPerUnit) / texelsPerUnit - origin.x;
            projection[3][1] += std::round(origin.y * texelsPerUnit) / texelsPerUnit - origin.y;

            return projection * view;
        }

        math::Frustum makeSunFrustum(const math::Mat4& matrix)
        {
            math::Frustum frustum = math::makeFrustum(matrix);
            frustum.planes[4] = {math::Vec3(0.0f), 1.0f};
            return frustum;
        }

        math::Frustum makeCasterFrustum(const math::Frustum& slice, const math::Vec3& sunDirection, float padding)
        {
            math::Frustum frustum = slice;

            for(math::Plane& plane : frustum.planes)
            {
                if(math::dot(plane.normal, sunDirection) < 0.0f)
                    plane = {math::Vec3(0.0f), 1.0f};
                else
                    plane.distance += padding;
            }

            return frustum;
        }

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
        renderer->m_sunPipelines = std::move(pipelines);
        return renderer;
    }

    void ShadowRenderer::createTargets(graph::RenderGraph& graph)
    {
        m_graph = &graph;

        const uint32_t sunSize = getSunAtlasSize();
        m_sunAtlas = graph.createTarget({"Sun shadows", graph::RenderGraph::k_depthFormat, {sunSize, sunSize}});
        m_localAtlas = graph.createTarget({"Local shadows", graph::RenderGraph::k_depthFormat, getLocalAtlasExtent()});
        m_wideSunMap = graph.createTarget({"Wide sun shadows", graph::RenderGraph::k_depthFormat, {1, 1}});
    }

    graph::TargetHandle ShadowRenderer::getSunAtlas() const
    {
        return m_sunAtlas;
    }

    graph::TargetHandle ShadowRenderer::getLocalAtlas() const
    {
        return m_localAtlas;
    }

    graph::TargetHandle ShadowRenderer::getWideSunMap() const
    {
        return m_wideSunMap;
    }

    void ShadowRenderer::setSettings(const ShadowSettings& settings)
    {
        if(settings.detail != m_settings.detail)
            forgetTiles();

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

    ShadowRenderer::TileRange ShadowRenderer::getTiles(size_t light) const
    {
        return light < m_lightTiles.size() ? m_lightTiles[light] : TileRange{};
    }

    bool ShadowRenderer::hasDrawnTiles() const
    {
        return std::any_of(m_slots.begin(), m_slots.end(), [](const TileSlot& slot) { return slot.drawn; });
    }

    void ShadowRenderer::markChanged(std::span<const math::AABB> sceneChanges)
    {
        for(TileSlot& slot : m_slots)
        {
            if(!slot.drawn)
                continue;

            const math::Frustum frustum = math::makeFrustum(slot.matrix);
            slot.drawn = std::none_of(sceneChanges.begin(), sceneChanges.end(), [&](const math::AABB& bounds) { return math::intersects(frustum, bounds); });
        }
    }

    void ShadowRenderer::forgetTiles()
    {
        for(TileSlot& slot : m_slots)
            slot.drawn = false;
    }

    void ShadowRenderer::update(const Camera& camera, const RenderSun& sun, std::span<const RenderLight> lights, size_t visibleLights, float wideSunRadius)
    {
        ++m_frame;
        m_stats = {};
        m_receiversFound = false;
        m_sunActive =m_settings.enabled && sun.castShadow && m_graph && m_graph->getTexture(m_sunAtlas).valid();

        if(m_sunActive)
            updateCascades(camera, sun.direction);

        updateWideSun(camera, sun, wideSunRadius);
        assignTiles(camera, lights, visibleLights);
    }

    void ShadowRenderer::updateWideSun(const Camera& camera, const RenderSun& sun, float radius)
    {
        m_wideSunActive = false;

        if(!m_graph)
            return;

        const bool needed = m_settings.enabled && radius > 0.0f;
        const uint32_t size = needed ? k_wideSunResolution : 1;

        if(m_graph->getExtent(m_wideSunMap).width != size)
            m_graph->resizeTarget(m_wideSunMap, {size, size});

        if(!needed || !sun.castShadow || !m_graph->getTexture(m_wideSunMap).valid())
            return;

        m_wideSunMatrix = makeSunMatrix(camera.getPosition(), radius, sun.direction, k_wideSunResolution);
        m_wideSunTexelSize = radius * 2.0f / static_cast<float>(k_wideSunResolution);
        m_wideSunActive = true;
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
                slot->drawn = false;
            }

            if(slot->matrix != tile.matrix)
            {
                slot->matrix = tile.matrix;
                slot->drawn = false;
            }

            tile.slot = static_cast<uint32_t>(slot - m_slots.begin());
        }
    }

    bool ShadowRenderer::isOutdated(const Tile& tile) const
    {
        return tile.needed && !m_slots[tile.slot].drawn;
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

    void ShadowRenderer::addSunViews(GpuDrawList& drawList, const DrawCounters& counters, const math::Vec3& sunDirection)
    {
        const math::Vec4 eye(sunDirection, 0.0f);

        if(m_sunActive)
        {
            for(uint32_t cascade = 0; cascade < k_cascadeCount; ++cascade)
            {
                const std::array<math::Frustum, 2> frustums{makeSunFrustum(m_cascadeMatrices[cascade]), m_cascadeCasterFrustums[cascade]};
                const DetailLimit detail{.error = m_cascadeTexelSizes[cascade]};
                m_cascadeViews[cascade] = drawList.addView(frustums, detail.at(m_settings.detail), DrawFilter::LightBlockers, counters.getAddress(DrawGroup::SunShadows), eye);

                if(m_receiversFound)
                    drawList.setReceivers(m_cascadeViews[cascade], m_receivers->getMap(cascade, m_cascadeMatrices[cascade]));
            }
        }

        if(m_wideSunActive)
        {
            const DetailLimit detail{.error = m_wideSunTexelSize};
            m_wideSunView = drawList.addView(makeSunFrustum(m_wideSunMatrix), detail.at(m_settings.detail), DrawFilter::LightBlockers, counters.getAddress(DrawGroup::WideSunShadows), eye);
        }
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
        if(m_wideSunActive)
            drawList.record(commands, scene, m_wideSunView, m_wideSunMatrix, m_sunPipelines);
    }

    void ShadowRenderer::renderLocal(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, const DrawCounters& counters)
    {
        m_outdatedTiles.clear();
        std::copy_if(m_tiles.begin(), m_tiles.end(), std::back_inserter(m_outdatedTiles), [this](const Tile& tile) { return isOutdated(tile); });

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
            const DetailLimit detail{.viewer = tile.position, .errorPerMetre = tile.texelPerMetre};
            drawList.addView(math::makeFrustum(tile.matrix), detail.at(m_settings.detail), DrawFilter::LightBlockers, counter);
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

            m_slots[tiles[i].slot].drawn = drawList.record(commands, scene, i, tiles[i].matrix, m_localPipelines);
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
        }

        if(m_wideSunActive)
        {
            data.wideSunTexture = m_graph->getTextureIndex(m_wideSunMap);
            data.wideSunTexelSize = m_wideSunTexelSize;
            data.wideSunMatrix = m_wideSunMatrix;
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

            m_cascadeMatrices[cascade] = makeSunMatrix(center, radius, sunDirection, m_settings.resolution);
            m_cascadeSplits[cascade] = splitFar;
            m_cascadeTexelSizes[cascade] = radius / texelsPerUnit;
            m_cascadeCasterFrustums[cascade] = makeCasterFrustum(makeCascadeSlice(camera, cascade), sunDirection, paddingTexels * m_cascadeTexelSizes[cascade]);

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
