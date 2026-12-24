#include "engine/scene_renderer.hpp"

#include "engine/assets/model_data.hpp"
#include "engine/components/light.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/shader_file.hpp"
#include "engine/sky_renderer.hpp"

#include "light_clusters.hpp"

#include "vellumix/core/log.hpp"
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
        constexpr uint32_t k_alphaMaskConstant = 0;

        constexpr uint32_t k_noMaterialSlot = 0xFFFFFFFFu;

        constexpr uint32_t k_minShadowResolution = 256;
        constexpr uint32_t k_maxShadowResolution = 4096;

        const float k_minConeAngle = math::radians(0.1f);
        const float k_maxConeAngle = math::radians(89.0f);

        struct PushConstants
        {
            math::Mat4 viewProjection;
            uint64_t objects;
            uint64_t materials;
            uint64_t scene;
            uint32_t materialIndex;
            uint64_t instances;
        };

        static_assert(offsetof(PushConstants, materials) == 72 && offsetof(PushConstants, scene) == 80 && offsetof(PushConstants, materialIndex) == 88 && offsetof(PushConstants, instances) == 96, "PushConstants must match the shader push block");

        struct SceneGpuData
        {
            math::Vec3 sunDirection{0.0f, 1.0f, 0.0f};
            float exposure{1.0f};
            math::Vec3 sunIlluminance{0.0f};
            uint32_t debugView{0};
            math::Vec3 ambientIlluminance{0.0f};
            uint32_t shadowTexture{k_noTexture};
            math::Vec3 cameraPosition{0.0f};
            float normalBias{0.0f};
            math::Vec3 cameraForward{0.0f, 0.0f, -1.0f};
            float filterRadius{1.0f};
            math::Vec4 cascadeSplits{0.0f};
            math::Vec4 cascadeTexelSizes{0.0f};
            std::array<math::Mat4, SceneRenderer::k_cascadeCount> shadowMatrices{};
            float shadowTexelSize{0.0f};
            uint32_t lightCount{0};
            float clusterSliceScale{0.0f};
            float clusterSliceBias{0.0f};
            math::Vec2 clusterTileScale{0.0f};
            uint64_t lights{0};
            uint64_t lightClusters{0};
            uint64_t lightIndices{0};
            math::Vec3 skyScale{0.0f};
            uint32_t iblTexture{k_noTexture};
            math::Vec2 cloudShadowOrigin{0.0f};
            float cloudShadowScale{0.0f};
            uint32_t cloudShadowTexture{k_noTexture};
        };

        static_assert(offsetof(SceneGpuData, cascadeSplits) == 80 && offsetof(SceneGpuData, shadowMatrices) == 112 && offsetof(SceneGpuData, lights) == 392 && offsetof(SceneGpuData, skyScale) == 416 && offsetof(SceneGpuData, cloudShadowOrigin) == 432 && sizeof(SceneGpuData) == 448, "SceneGpuData must match the shader SceneData block");

        uint64_t makeSortKey(bool masked, uint32_t meshIndex, uint32_t materialIndex)
        {
            return (uint64_t(masked) << 63) | (uint64_t(meshIndex & 0x7FFFFFFFu) << 32) | materialIndex;
        }

        bool isVisible(const math::Frustum& frustum, const LightBounds& bounds)
        {
            return std::all_of(frustum.planes.begin(), frustum.planes.end(), [&bounds](const math::Plane& plane)
            {
                return math::dot(plane.normal, bounds.position) + plane.distance >= -bounds.radius;
            });
        }

        LightBounds makeSpotBounds(const math::Vec3& position, const math::Vec3& direction, float range, float outerAngle)
        {
            const float cosAngle = std::cos(outerAngle);

            if(outerAngle > math::radians(45.0f))
                return {position + direction * (range * cosAngle), range * std::sin(outerAngle)};

            const float radius = range / (2.0f * cosAngle);
            return {position + direction * radius, radius};
        }
    } //namespace

    std::unique_ptr<SceneRenderer> SceneRenderer::create(AssetStore& store, gpu::Format colorFormat, gpu::Format depthFormat)
    {
        using Vertex = assets::MeshVertex;

        static_assert(sizeof(ObjectData) == 112, "ObjectData must match the shader ObjectData struct");
        static_assert(sizeof(MaterialGpuData) == 48, "MaterialGpuData must match the shader MaterialData struct");
        static_assert(sizeof(LightGpuData) == 48, "LightGpuData must match the shader Light struct");

        gpu::GraphicsPipelineDesc opaque;
        opaque.vertexShader = loadSpirv(VLX_SHADER_DIR "/static_mesh.vert.spv");
        opaque.fragmentShader = loadSpirv(VLX_SHADER_DIR "/static_mesh.frag.spv");

        if(opaque.vertexShader.empty() || opaque.fragmentShader.empty())
            return nullptr;

        opaque.colorFormat = colorFormat;
        opaque.depthFormat = depthFormat;
        opaque.cullMode = gpu::CullMode::Back;
        opaque.vertexStride = sizeof(Vertex);
        opaque.vertexAttributes =
        {
            {0, gpu::VertexFormat::Float3, offsetof(Vertex, position)},
            {1, gpu::VertexFormat::Float3, offsetof(Vertex, normal)},
            {2, gpu::VertexFormat::Float2, offsetof(Vertex, uv)},
        };

        gpu::GraphicsPipelineDesc masked = opaque;
        masked.cullMode = gpu::CullMode::None;
        masked.constants = {{k_alphaMaskConstant, 1}};

        gpu::GraphicsPipelineDesc shadowOpaque;
        shadowOpaque.vertexShader = opaque.vertexShader;
        shadowOpaque.depthFormat = graph::RenderGraph::k_depthFormat;
        shadowOpaque.cullMode = gpu::CullMode::Back;
        shadowOpaque.vertexStride = opaque.vertexStride;
        shadowOpaque.vertexAttributes = opaque.vertexAttributes;
        shadowOpaque.depthClamp = true;
        shadowOpaque.depthBiasConstant = 1.0f;
        shadowOpaque.depthBiasSlope = 1.5f;

        gpu::GraphicsPipelineDesc shadowMasked = shadowOpaque;
        shadowMasked.cullMode = gpu::CullMode::None;
        shadowMasked.fragmentShader = loadSpirv(VLX_SHADER_DIR "/shadow_masked.frag.spv");

        if(shadowMasked.fragmentShader.empty())
            return nullptr;

        auto renderer = std::unique_ptr<SceneRenderer>(new SceneRenderer(store));
        renderer->m_opaquePipeline = std::move(opaque);
        renderer->m_maskedPipeline = std::move(masked);
        renderer->m_shadowOpaquePipeline = std::move(shadowOpaque);
        renderer->m_shadowMaskedPipeline = std::move(shadowMasked);
        return renderer;
    }

    SceneRenderer::SceneRenderer(AssetStore& store) : m_assets(store), m_lightClusters(std::make_unique<LightClusters>())
    {

    }

    SceneRenderer::~SceneRenderer() = default;

    void SceneRenderer::addPasses(graph::RenderGraph& graph, graph::TargetHandle output)
    {
        m_graph = &graph;
        m_output = output;

        const uint32_t atlasSize = getAtlasSize();
        m_shadowAtlas = graph.createTarget({"Sun shadows", graph::RenderGraph::k_depthFormat, {atlasSize, atlasSize}});
        m_depth = graph.createTarget({"Scene depth", graph::RenderGraph::k_depthFormat, {}, output});

        auto shadowPass = std::make_unique<graph::RenderGraphPass>();
        shadowPass->name = "Sun shadows";
        shadowPass->depth = m_shadowAtlas;
        shadowPass->execute = [this](gpu::CommandList& commands)
        {
            m_shadowsRendered = false;

            if(m_scene && m_camera && gatherScene(commands, *m_scene))
                renderShadows(commands, *m_scene, *m_camera);
        };

        graph.addPass(std::move(shadowPass));

        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Scene";
        pass->color = output;
        pass->depth = m_depth;
        pass->clear = {0.1f, 0.1f, 0.12f, 1.0f};
        pass->reads = {m_shadowAtlas};
        pass->execute = [this](gpu::CommandList& commands)
        {
            if(m_scene && m_camera)
                render(commands, *m_scene, *m_camera);
        };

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

    void SceneRenderer::setSky(const SkyRenderer* sky)
    {
        m_sky = sky;
    }

    graph::TargetHandle SceneRenderer::getDepthTarget() const
    {
        return m_depth;
    }

    void SceneRenderer::render(gpu::CommandList& commands, Scene& scene, const Camera& camera)
    {
        const math::Mat4 viewProjection = camera.getProjectionMatrix() * camera.getViewMatrix();

        const uint64_t sceneData = writeSceneData(commands, scene, camera);

        if(sceneData == 0 || (!m_gathered && !gatherScene(commands, scene)))
        {
            m_gathered = false;
            return;
        }

        m_stats.visibleObjects = cullView(math::makeFrustum(viewProjection));
        recordDrawList(commands, viewProjection, sceneData, m_opaquePipeline, m_maskedPipeline);

        m_gathered = false;
    }

    void SceneRenderer::setAmbientIlluminance(const math::Vec3& illuminance)
    {
        m_ambientIlluminance = illuminance;
    }

    const math::Vec3& SceneRenderer::getAmbientIlluminance() const
    {
        return m_ambientIlluminance;
    }

    void SceneRenderer::setDebugView(DebugView view)
    {
        m_debugView = view;
    }

    DebugView SceneRenderer::getDebugView() const
    {
        return m_debugView;
    }

    void SceneRenderer::setShadowSettings(const ShadowSettings& settings)
    {
        ShadowSettings clamped = settings;
        clamped.resolution = std::clamp(settings.resolution, k_minShadowResolution, k_maxShadowResolution);
        clamped.distance = std::max(settings.distance, 1.0f);
        clamped.splitLambda = std::clamp(settings.splitLambda, 0.0f, 1.0f);
        clamped.normalBias = std::max(settings.normalBias, 0.0f);
        clamped.filterRadius = std::max(settings.filterRadius, 0.0f);

        const uint32_t previousAtlasSize = getAtlasSize();
        m_shadowSettings = clamped;
        const uint32_t atlasSize = getAtlasSize();

        if(atlasSize != previousAtlasSize && m_graph && m_shadowAtlas.valid())
            m_graph->resizeTarget(m_shadowAtlas, {atlasSize, atlasSize});
    }

    uint32_t SceneRenderer::getAtlasSize() const
    {
        return m_shadowSettings.enabled ? m_shadowSettings.resolution * 2 : 1;
    }

    const ShadowSettings& SceneRenderer::getShadowSettings() const
    {
        return m_shadowSettings;
    }

    void SceneRenderer::setLightClustering(bool enabled)
    {
        m_lightClustering = enabled;
    }

    bool SceneRenderer::isLightClustering() const
    {
        return m_lightClustering;
    }

    SceneRenderer::Sun SceneRenderer::findSun(Scene& scene)
    {
        Sun sun;
        uint32_t sunCount = 0;

        scene.each<components::DirectionalLight>([&](Entity entity, const components::DirectionalLight& light)
        {
            if(sunCount++ > 0)
                return;

            sun.direction = math::normalize(entity.transform().rotation * math::Vec3(0.0f, 0.0f, 1.0f));
            sun.illuminance = light.color * light.illuminance;
            sun.castShadow = light.castShadow;
        });

        if(sunCount > 1 && !m_warnedExtraSuns)
        {
            VLX_WARN("Scene has {} directional lights, only the first one is used", sunCount);
            m_warnedExtraSuns = true;
        }

        return sun;
    }

    void SceneRenderer::gatherLights(Scene& scene, const Camera& camera)
    {
        m_lights.clear();
        m_lightBounds.clear();
        m_stats.lights = 0;

        const math::Frustum frustum = math::makeFrustum(camera.getProjectionMatrix() * camera.getViewMatrix());

        const auto addLight = [&](const LightGpuData& light, const LightBounds& bounds)
        {
            ++m_stats.lights;

            if(light.range <= 0.0f || !isVisible(frustum, bounds))
                return;

            m_lights.push_back(light);
            m_lightBounds.push_back(bounds);
        };

        scene.each<components::PointLight>([&](Entity entity, const components::PointLight& component)
        {
            LightGpuData light;
            light.position = entity.transform().position;
            light.range = component.range;
            light.intensity = component.color * component.intensity;

            addLight(light, {light.position, light.range});
        });

        scene.each<components::SpotLight>([&](Entity entity, const components::SpotLight& component)
        {
            const float outerAngle = std::clamp(component.outerConeAngle, k_minConeAngle, k_maxConeAngle);
            const float innerAngle = std::clamp(component.innerConeAngle, 0.0f, outerAngle);
            const float cosOuter = std::cos(outerAngle);

            LightGpuData light;
            light.position = entity.transform().position;
            light.range = component.range;
            light.intensity = component.color * component.intensity;
            light.direction = math::normalize(entity.transform().rotation * math::Vec3(0.0f, 0.0f, -1.0f));
            light.coneScale = 1.0f / std::max(std::cos(innerAngle) - cosOuter, 1e-4f);
            light.coneOffset = -cosOuter * light.coneScale;

            addLight(light, makeSpotBounds(light.position, light.direction, light.range, outerAngle));
        });

        m_stats.visibleLights = static_cast<uint32_t>(m_lights.size());
    }

    SceneRenderer::LightAddresses SceneRenderer::writeLights(gpu::CommandList& commands, const Camera& camera)
    {
        if(m_lights.empty())
            return {};

        if(m_lightClustering)
            m_lightClusters->build(camera, m_lightBounds);
        else
            m_lightClusters->buildUnculled(camera, static_cast<uint32_t>(m_lights.size()));

        const auto upload = [&commands](const auto& items) -> uint64_t
        {
            const gpu::FrameMemory memory = commands.allocateFrameMemory(std::max(items.size_bytes(), size_t(16)), 16);

            if(!memory.valid())
                return 0;

            if(!items.empty())
                std::memcpy(memory.data, items.data(), items.size_bytes());

            return memory.deviceAddress;
        };

        const LightAddresses addresses{upload(std::span<const LightGpuData>(m_lights)), upload(m_lightClusters->getClusters()), upload(m_lightClusters->getLightIndices())};

        if(addresses.lights == 0 || addresses.clusters == 0 || addresses.indices == 0)
            return {};

        return addresses;
    }

    void SceneRenderer::renderShadows(gpu::CommandList& commands, Scene& scene, const Camera& camera)
    {
        m_stats.shadowCasters = 0;

        if(!m_shadowSettings.enabled)
            return;

        const Sun sun = findSun(scene);

        if(!sun.castShadow)
            return;

        updateCascades(camera, sun.direction);

        const uint32_t resolution = m_shadowSettings.resolution;

        for(uint32_t cascade = 0; cascade < k_cascadeCount; ++cascade)
        {
            gpu::Rect2D rect;
            rect.x = static_cast<int32_t>((cascade % 2) * resolution);
            rect.y = static_cast<int32_t>((cascade / 2) * resolution);
            rect.width = resolution;
            rect.height = resolution;

            commands.setViewport(rect);
            commands.setScissor(rect);

            math::Frustum frustum = math::makeFrustum(m_cascadeMatrices[cascade]);
            frustum.planes[4] = {math::Vec3(0.0f), 1.0f};

            m_stats.shadowCasters += cullView(frustum);

            recordDrawList(commands, m_cascadeMatrices[cascade], 0, m_shadowOpaquePipeline, m_shadowMaskedPipeline);
        }

        m_shadowsRendered = true;
    }

    void SceneRenderer::updateCascades(const Camera& camera, const math::Vec3& sunDirection)
    {
        const float nearPlane = camera.getNear();
        const float farPlane = std::max(std::min(m_shadowSettings.distance, camera.getFar()), nearPlane + 0.1f);
        const float tanHalfFov = std::tan(math::radians(camera.getFOV()) * 0.5f);
        const float aspect = camera.getAspect();
        const float cornerSlopeSquared = tanHalfFov * tanHalfFov * (1.0f + aspect * aspect);
        const float lambda = m_shadowSettings.splitLambda;
        const float texelsPerUnit = static_cast<float>(m_shadowSettings.resolution) * 0.5f;
        const math::Vec3 up = std::abs(sunDirection.y) > 0.99f ? math::Vec3(0.0f, 0.0f, 1.0f) : math::Vec3(0.0f, 1.0f, 0.0f);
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
            const math::Mat4 view = math::lookAt(center + sunDirection * radius, center, up);
            math::Mat4 projection = math::ortho(-radius, radius, -radius, radius, 0.0f, radius * 2.0f);

            const math::Vec4 origin = projection * view * math::Vec4(0.0f, 0.0f, 0.0f, 1.0f);
            projection[3][0] += std::round(origin.x * texelsPerUnit) / texelsPerUnit - origin.x;
            projection[3][1] += std::round(origin.y * texelsPerUnit) / texelsPerUnit - origin.y;

            m_cascadeMatrices[cascade] = projection * view;
            m_cascadeSplits[cascade] = splitFar;
            m_cascadeTexelSizes[cascade] = radius / texelsPerUnit;

            splitNear = splitFar;
        }
    }

    uint64_t SceneRenderer::writeSceneData(gpu::CommandList& commands, Scene& scene, const Camera& camera)
    {
        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(SceneGpuData), 16);

        if(!memory.valid())
            return 0;

        const Sun sun = findSun(scene);

        SceneGpuData data;
        data.sunDirection = sun.direction;
        data.sunIlluminance = sun.illuminance;
        data.exposure = camera.getExposureScale();
        data.debugView = static_cast<uint32_t>(m_debugView);
        data.ambientIlluminance = m_ambientIlluminance;
        data.cameraPosition = camera.getPosition();
        data.cameraForward = camera.getForward();
        data.normalBias = m_shadowSettings.normalBias;
        data.filterRadius = m_shadowSettings.filterRadius;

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

        if(m_shadowsRendered && m_graph)
        {
            data.shadowTexture = m_graph->getTextureIndex(m_shadowAtlas);
            data.cascadeSplits = m_cascadeSplits;
            data.cascadeTexelSizes = m_cascadeTexelSizes;
            data.shadowMatrices = m_cascadeMatrices;
            data.shadowTexelSize = 1.0f / static_cast<float>(m_shadowSettings.resolution * 2);
        }

        gatherLights(scene, camera);

        const gpu::Extent2D extent = m_graph ? m_graph->getExtent(m_output) : gpu::Extent2D{};
        const LightAddresses lightAddresses = extent.width > 0 && extent.height > 0 ? writeLights(commands, camera) : LightAddresses{};

        if(lightAddresses.lights != 0)
        {
            data.lightCount = static_cast<uint32_t>(m_lights.size());
            data.clusterSliceScale = m_lightClusters->getSliceScale();
            data.clusterSliceBias = m_lightClusters->getSliceBias();
            data.clusterTileScale = {float(LightClusters::k_countX) / float(extent.width), float(LightClusters::k_countY) / float(extent.height)};
            data.lights = lightAddresses.lights;
            data.lightClusters = lightAddresses.clusters;
            data.lightIndices = lightAddresses.indices;
        }

        std::memcpy(memory.data, &data, sizeof(data));
        return memory.deviceAddress;
    }

    const SceneRenderer::Stats& SceneRenderer::getStats() const
    {
        return m_stats;
    }

    bool SceneRenderer::gatherScene(gpu::CommandList& commands, Scene& scene)
    {
        m_gathered = false;
        m_objects.clear();
        m_objectInfos.clear();
        m_objectItems.clear();
        m_materials.clear();
        std::fill(m_materialSlots.begin(), m_materialSlots.end(), k_noMaterialSlot);

        MaterialGpuData& fallback = m_materials.emplace_back();
        fallback.baseColorFactor = math::Vec4(0.8f, 0.8f, 0.8f, 1.0f);
        fallback.baseColorTexture = k_noTexture;
        fallback.normalTexture = k_noTexture;
        fallback.ormTexture = k_noTexture;

        scene.each<components::StaticMesh>([this](Entity entity, components::StaticMesh& staticMesh)
        {
            const Mesh* mesh = m_assets.get(staticMesh.mesh);

            if(!mesh)
                return;

            const math::Mat4 model = entity.transform().matrix();
            const math::Mat3 normalMatrix = math::Mat3(math::transpose(math::inverse(model)));

            const uint32_t objectIndex = static_cast<uint32_t>(m_objects.size());

            ObjectData& objectData = m_objects.emplace_back();
            objectData.model = model;
            objectData.normalMatrix[0] = math::Vec4(normalMatrix[0], 0.0f);
            objectData.normalMatrix[1] = math::Vec4(normalMatrix[1], 0.0f);
            objectData.normalMatrix[2] = math::Vec4(normalMatrix[2], 0.0f);

            ObjectInfo& info = m_objectInfos.emplace_back();
            info.bounds = math::transform(mesh->bounds, model);
            info.firstItem = static_cast<uint32_t>(m_objectItems.size());

            for(const MeshSection& section : mesh->sections)
            {
                const Material* material = m_assets.get(section.material);
                const bool isMasked = material && material->alphaMode == assets::AlphaMode::Mask;
                const uint32_t materialIndex = material ? getMaterialIndex(section.material) : 0;

                const uint64_t key = makeSortKey(isMasked, staticMesh.mesh.index, materialIndex);

                m_objectItems.push_back({key, mesh, section.firstIndex, section.indexCount, materialIndex, objectIndex});
            }

            info.itemCount = static_cast<uint32_t>(m_objectItems.size()) - info.firstItem;
        });

        m_stats.objects = static_cast<uint32_t>(m_objects.size());
        m_objectsAddress = 0;
        m_materialsAddress = 0;

        if(!m_objects.empty())
        {
            const gpu::FrameMemory objectMemory = commands.allocateFrameMemory(m_objects.size() * sizeof(ObjectData), 16);
            const gpu::FrameMemory materialMemory = commands.allocateFrameMemory(m_materials.size() * sizeof(MaterialGpuData), 16);

            if(!objectMemory.valid() || !materialMemory.valid())
                return false;

            std::memcpy(objectMemory.data, m_objects.data(), m_objects.size() * sizeof(ObjectData));
            std::memcpy(materialMemory.data, m_materials.data(), m_materials.size() * sizeof(MaterialGpuData));

            m_objectsAddress = objectMemory.deviceAddress;
            m_materialsAddress = materialMemory.deviceAddress;
        }

        m_gathered = true;
        return true;
    }

    uint32_t SceneRenderer::cullView(const math::Frustum& frustum)
    {
        m_drawItems.clear();
        uint32_t visible = 0;

        for(const ObjectInfo& info : m_objectInfos)
        {
            if(!math::intersects(frustum, info.bounds))
                continue;

            ++visible;

            const auto first = m_objectItems.begin() + info.firstItem;
            m_drawItems.insert(m_drawItems.end(), first, first + info.itemCount);
        }

        std::sort(m_drawItems.begin(), m_drawItems.end(), [](const DrawItem& a, const DrawItem& b)
        {
            return a.sortKey != b.sortKey ? a.sortKey < b.sortKey : a.firstIndex < b.firstIndex;
        });

        return visible;
    }

    uint32_t SceneRenderer::getMaterialIndex(MaterialId id)
    {
        if(id.index >= m_materialSlots.size())
            m_materialSlots.resize(id.index + 1, k_noMaterialSlot);

        uint32_t& slot = m_materialSlots[id.index];

        if(slot != k_noMaterialSlot)
            return slot;

        const Material* material = m_assets.get(id);
        const gpu::Texture* baseColor = m_assets.get(material->baseColor);
        const gpu::Texture* normal = m_assets.get(material->normal);
        const gpu::Texture* orm = m_assets.get(material->orm);

        slot = static_cast<uint32_t>(m_materials.size());

        MaterialGpuData& data = m_materials.emplace_back();
        data.baseColorFactor = material->baseColorFactor;
        data.baseColorTexture = baseColor ? baseColor->getIndex() : k_noTexture;
        data.normalTexture = normal ? normal->getIndex() : k_noTexture;
        data.ormTexture = orm ? orm->getIndex() : k_noTexture;
        data.alphaCutoff = material->alphaCutoff;
        data.metallic = material->metallic;
        data.roughness = material->roughness;
        data.occlusionStrength = material->occlusionStrength;

        return slot;
    }

    void SceneRenderer::recordDrawList(gpu::CommandList& commands, const math::Mat4& viewProjection, uint64_t sceneData, const gpu::GraphicsPipelineDesc& opaque, const gpu::GraphicsPipelineDesc& masked)
    {
        const Mesh* boundMesh = nullptr;
        int boundPipeline = -1;

        if(m_drawItems.empty())
            return;

        const gpu::FrameMemory instanceMemory = commands.allocateFrameMemory(m_drawItems.size() * sizeof(uint32_t), 16);
        if(!instanceMemory.valid())
            return;

        auto* instances = static_cast<uint32_t*>(instanceMemory.data);

        for(size_t i = 0; i < m_drawItems.size(); ++i)
            instances[i] = m_drawItems[i].objectIndex;

        size_t start = 0;

        while(start < m_drawItems.size())
        {
            const DrawItem& first = m_drawItems[start];

            size_t end = start + 1;
            while(end < m_drawItems.size() && sameDraw(first, m_drawItems[end]))
                ++end;

            const int pipeline = static_cast<int>(first.sortKey >> 63);

            if(pipeline != boundPipeline)
            {
                commands.bindPipeline(pipeline == 1 ? masked : opaque);
                boundPipeline = pipeline;
                boundMesh = nullptr;
            }

            if(first.mesh != boundMesh)
            {
                commands.bindVertexBuffer(*first.mesh->vertexBuffer);
                commands.bindIndexBuffer(*first.mesh->indexBuffer);
                boundMesh = first.mesh;
            }

            PushConstants push;
            push.viewProjection = viewProjection;
            push.objects = m_objectsAddress;
            push.materials = m_materialsAddress;
            push.scene = sceneData;
            push.materialIndex = first.materialIndex;
            push.instances = instanceMemory.deviceAddress;

            commands.pushConstants(&push, sizeof(push));
            commands.drawIndexed(first.indexCount, first.firstIndex, 0, static_cast<uint32_t>(end - start), static_cast<uint32_t>(start));

            start = end;
        }
    }
} //namespace vlx::engine
