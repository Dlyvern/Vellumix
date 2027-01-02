#ifndef VLX_ENGINE_SCENE_RENDERER_HPP
#define VLX_ENGINE_SCENE_RENDERER_HPP

#include "engine/ambient_occlusion_settings.hpp"
#include "engine/asset_store.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/bounced_light_settings.hpp"
#include "engine/camera.hpp"
#include "engine/contact_shadow_settings.hpp"
#include "engine/detail_level.hpp"
#include "engine/fog_settings.hpp"
#include "engine/probe_fill_status.hpp"
#include "engine/probe_settings.hpp"
#include "engine/reflection_settings.hpp"
#include "engine/scene.hpp"
#include "engine/scene_programs.hpp"
#include "engine/shadow_settings.hpp"
#include "engine/texture_needs.hpp"
#include "engine/when_missing.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class GamePack;

    namespace assets
    {
        struct MaterialFile;
    }

    enum class DebugView : uint32_t
    {
        Lit,
        BaseColor,
        Normal,
        Roughness,
        Metallic,
        Occlusion,
        Cascades,
        LightCount,
        Emissive,
        Motion,
        Reflections,
        MirrorRays,
        BouncedLight,
        ContactShadows,
        TextureDetail,
        LocalExposure
    };

    constexpr bool showsLighting(DebugView view)
    {
        return view == DebugView::Lit || view == DebugView::Cascades || view == DebugView::LightCount || view == DebugView::Reflections || view == DebugView::MirrorRays || view == DebugView::BouncedLight || view == DebugView::LocalExposure;
    }

    constexpr bool showsMeshes(DebugView view)
    {
        return view != DebugView::Motion && view != DebugView::Reflections && view != DebugView::MirrorRays && view != DebugView::BouncedLight && view != DebugView::ContactShadows;
    }

    class AmbientOcclusion;
    class BackgroundBlur;
    class BackgroundPicture;
    class BouncedLight;
    class ContactShadows;
    class DecalRenderer;
    class DrawCounters;
    class FarWorld;
    class FileStreamer;
    class FogRenderer;
    class GpuDrawList;
    class LightClusters;
    class LookPipelines;
    class ObjectMotion;
    class PlacedMeshes;
    class PlantLeans;
    class ProbeArchive;
    class ProbeRenderer;
    class ProgramPipelines;
    class Reflections;
    class RenderScene;
    class SceneSurface;
    class ScreenMotion;
    class ScreenRays;
    class ShadowRenderer;
    class SkyRenderer;
    class SoftLight;
    class SoftSunShadows;
    class TextureViewer;
    class TranslucentRenderer;
    class WorldGaps;
    struct LightBounds;
    struct ScenePipelines;
    struct RenderLight;
    struct SceneGpuData;

    class SceneRenderer
    {
    public:
        static std::unique_ptr<SceneRenderer> create(gpu::Device& device, AssetStore& store, FileStreamer& streamer, core::ThreadPool& threadPool, gpu::Format colorFormat, gpu::Format depthFormat);
        ~SceneRenderer();
        SceneRenderer(const SceneRenderer&) = delete;
        SceneRenderer& operator=(const SceneRenderer&) = delete;

        void preparePipelines(gpu::Device& device);

        void addLightingPasses(graph::RenderGraph& graph, graph::TargetHandle output);
        void addPasses(graph::RenderGraph& graph);
        void addScreenRayPasses(graph::RenderGraph& graph, graph::TargetHandle motion);
        void addFogPass(graph::RenderGraph& graph);
        void addTranslucentPasses(graph::RenderGraph& graph, graph::TargetHandle motion);
        void addObjectMotionPass(graph::RenderGraph& graph, graph::TargetHandle motion);

        void setScene(Scene* scene);
        void setCamera(const Camera* camera);
        void setSky(SkyRenderer* sky);
        void setFarWorld(FarWorld* farWorld);

        void setJitter(const math::Vec2& pixels);
        const math::Vec2& getJitter() const;

        void setTextureBias(float bias);
        void setTextureStreaming(bool enabled);
        const TextureNeeds& getTextureNeeds() const;
        float getTextureBias() const;

        void setObjectMotion(bool enabled);
        bool isObjectMotion() const;

        void setTranslucentMotion(bool enabled);
        const ScreenMotion& getScreenMotion() const;

        bool usesReflections() const;
        bool usesBouncedLight() const;

        void advance(float seconds);
        void resetHistory();

        struct MovingPlant
        {
            uint64_t objects{0};
            uint64_t wind{0};
            uint32_t object{0};
            math::AABB bounds;
        };

        std::optional<MovingPlant> findMovingPlant(Entity entity) const;

        struct DrawnObject
        {
            uint64_t objects{0};
            uint64_t materials{0};
            uint64_t boxValues{0};
            float materialTime{0.0f};
            uint32_t object{0};
        };

        std::optional<DrawnObject> findDrawnObject(Entity entity) const;
        std::optional<uint32_t> findMaterialIndex(MaterialId material) const;

        graph::TargetHandle getDepthTarget() const;

        void setAmbientIlluminance(const math::Vec3& illuminance);
        const math::Vec3& getAmbientIlluminance() const;

        void setEmissiveStrength(float strength);
        float getEmissiveStrength() const;

        void setDebugView(DebugView view);
        DebugView getDebugView() const;

        void setModelDetail(DetailLevel detail);
        DetailLevel getModelDetail() const;
        void setFarDetail(DetailLevel detail);

        void setShadowSettings(const ShadowSettings& settings);
        const ShadowSettings& getShadowSettings() const;

        void setProbeSettings(const ProbeSettings& settings);
        const ProbeSettings& getProbeSettings() const;

        void setSceneLoading(bool loading);
        void setShadersLoading(bool loading);
        void openProbeFile(const std::filesystem::path& cacheDirectory, assets::AssetId scene);
        void openProbeFile(const GamePack& pack, assets::AssetId scene);
        void closeProbeFile();
        void saveProbeFile(const std::filesystem::path& cacheDirectory, assets::AssetId scene);

        bool canFillProbes() const;
        void startProbeFill();
        void stopProbeFill();
        const ProbeFillStatus& getProbeFillStatus() const;
        bool isPicturePaused() const;

        void setAmbientOcclusionSettings(const AmbientOcclusionSettings& settings);
        const AmbientOcclusionSettings& getAmbientOcclusionSettings() const;

        void setReflectionSettings(const ReflectionSettings& settings);
        const ReflectionSettings& getReflectionSettings() const;

        void setBouncedLightSettings(const BouncedLightSettings& settings);
        const BouncedLightSettings& getBouncedLightSettings() const;

        void setContactShadowSettings(const ContactShadowSettings& settings);
        const ContactShadowSettings& getContactShadowSettings() const;

        void setFogSettings(const FogSettings& settings);
        const FogSettings& getFogSettings() const;

        void setLightClustering(bool enabled);
        bool isLightClustering() const;

        struct Stats
        {
            uint32_t objects{0};
            uint32_t visibleObjects{0};
            uint32_t shadowCasters{0};
            uint32_t lights{0};
            uint32_t visibleLights{0};
            uint32_t localShadowCasters{0};
            uint32_t shadowedLights{0};
            uint32_t shadowCastingLights{0};
            uint32_t redrawnShadowTiles{0};
            uint64_t cameraTriangles{0};
            uint64_t sunShadowTriangles{0};
            uint64_t localShadowTriangles{0};
            uint64_t probeTriangles{0};
            uint32_t probes{0};
            uint32_t readyProbes{0};
            uint32_t probeLooks{0};
            uint32_t probeRestores{0};
            uint32_t cachedProbes{0};
            uint32_t savedProbes{0};
            uint64_t probeMemoryBytes{0};
            uint64_t probeCacheBytes{0};
            uint64_t savedProbeBytes{0};
        };

        const Stats& getStats() const;

    private:
        struct LightGpuData
        {
            math::Vec3 position{0.0f};
            float range{0.0f};
            math::Vec3 intensity{0.0f};
            float coneScale{0.0f};
            math::Vec3 direction{0.0f, 0.0f, -1.0f};
            float coneOffset{1.0f};
            uint32_t shadowTile{0};
            uint32_t shadowTileCount{0};
            uint32_t padding[2]{};
        };

        struct LightAddresses
        {
            uint64_t lights{0};
            uint64_t clusters{0};
            uint64_t indices{0};
            uint64_t probeLights{0};
        };

        friend class Pipelines;

        SceneRenderer(gpu::Device& device, AssetStore& store, FileStreamer& streamer, core::ThreadPool& threadPool);

        void prepareUnusedLooks();
        void prepareScene(Scene& scene);
        bool prepareMesh(MeshId mesh);
        bool prepareMaterial(MaterialId material);
        bool prepareMaterial(const assets::MaterialFile& material, ProgramId program);
        bool isPreparing() const;
        void setWhenMissing(WhenMissing whenMissing);
        WhenMissing getWhenMissing() const;
        std::vector<std::string> takeMaterialsNotReady();

        void gather(gpu::CommandList& commands);
        void updateFarView();
        bool isSceneUnfinished() const;
        WorldGaps findGaps() const;
        void updateProbes(std::span<const math::AABB> changes);
        void updateProbeLighting();
        void fillProbes(gpu::CommandList& commands);
        void readDrawCounters();
        math::Vec3 getSunIlluminance() const;
        bool castsSunShadow() const;
        bool hasSunRays() const;
        math::Vec2 getScreenShift() const;
        math::Mat4 getJitteredProjection(const Camera& camera) const;
        math::Mat4 getJitteredViewProjection(const Camera& camera) const;
        void cull(gpu::CommandList& commands, const Camera& camera);
        void cullSunShadows(gpu::CommandList& commands, const Camera& camera);
        bool usesAmbientOcclusion() const;
        void renderDepth(gpu::CommandList& commands, const Camera& camera);
        void renderAmbientOcclusion(gpu::CommandList& commands);
        bool usesContactShadows() const;
        void renderContactShadows(gpu::CommandList& commands);
        void renderSoftSunShadows(gpu::CommandList& commands);
        void renderDecals(gpu::CommandList& commands);
        bool usesSoftLightPass() const;
        void prepareSurface();
        ProgramPipelines& getLitPipelines() const;
        void renderScene(gpu::CommandList& commands);
        void drawObjects(gpu::CommandList& commands, const Camera& camera);
        void renderSoftLight(gpu::CommandList& commands);
        void renderProbeBalls(gpu::CommandList& commands);
        void startScreenRays(gpu::CommandList& commands);
        void renderBouncedLight(gpu::CommandList& commands);
        void renderReflections(gpu::CommandList& commands);
        bool usesFog() const;
        bool hasLampsNearby(float distance) const;
        void fillFog(gpu::CommandList& commands);
        bool blursBackground() const;
        bool bendsBackground() const;
        void blurBackground(gpu::CommandList& commands);
        bool reflectsOnTranslucent() const;
        uint64_t writeTranslucentRays(gpu::CommandList& commands) const;
        void renderTranslucent(gpu::CommandList& commands, bool behindScatter);
        void renderTranslucentMotion(gpu::CommandList& commands);
        void renderObjectMotion(gpu::CommandList& commands, graph::TargetHandle motion);
        void chooseLights(const Camera& camera);
        void fillLightData();
        LightAddresses writeLights(gpu::CommandList& commands, const Camera& camera);
        SceneGpuData makeSceneData(const Camera& camera) const;
        uint64_t writeSceneData(gpu::CommandList& commands, const Camera& camera);
        static uint64_t writeSceneData(gpu::CommandList& commands, const SceneGpuData& data);

        AssetStore& m_assets;
        Scene* m_scene{nullptr};
        const Camera* m_camera{nullptr};
        Camera m_viewer;
        SkyRenderer* m_sky{nullptr};
        FarWorld* m_farWorld{nullptr};
        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_output;
        graph::TargetHandle m_depth;
        std::unique_ptr<ShadowRenderer> m_shadows;
        std::unique_ptr<ProbeRenderer> m_probes;
        std::unique_ptr<ProbeArchive> m_probeArchive;
        bool m_sceneLoading{false};
        bool m_shadersLoading{false};
        bool m_wasLoading{false};
        uint64_t m_probeData{0};
        std::unique_ptr<AmbientOcclusion> m_ambientOcclusion;
        std::unique_ptr<SceneSurface> m_surface;
        std::unique_ptr<SoftLight> m_softLight;
        std::unique_ptr<ScreenRays> m_screenRays;
        std::unique_ptr<ContactShadows> m_contactShadows;
        std::unique_ptr<SoftSunShadows> m_softSunShadows;
        std::unique_ptr<DecalRenderer> m_decals;
        std::unique_ptr<BouncedLight> m_bouncedLight;
        std::unique_ptr<Reflections> m_reflections;
        std::unique_ptr<FogRenderer> m_fog;
        std::unique_ptr<BackgroundBlur> m_backgroundBlur;
        std::unique_ptr<BackgroundPicture> m_backgroundPicture;
        std::unique_ptr<TranslucentRenderer> m_translucent;
        std::unique_ptr<LookPipelines> m_looks;
        std::unique_ptr<RenderScene> m_renderScene;
        std::unique_ptr<PlantLeans> m_plantLeans;
        std::unique_ptr<GpuDrawList> m_drawList;
        std::unique_ptr<GpuDrawList> m_sunDrawList;
        std::unique_ptr<GpuDrawList> m_tileDrawList;
        std::unique_ptr<DrawCounters> m_drawCounters;
        uint32_t m_cameraView{0};
        std::unique_ptr<ObjectMotion> m_objectMotion;
        std::optional<uint32_t> m_movedView;
        bool m_objectMotionEnabled{false};
        std::unique_ptr<ScreenMotion> m_screenMotion;
        bool m_translucentMotionEnabled{false};
        std::unique_ptr<ScenePipelines> m_pipelines;
        std::unique_ptr<LightClusters> m_lightClusters;
        std::vector<RenderLight> m_lights;
        std::vector<LightBounds> m_visibleBounds;
        std::vector<uint32_t> m_probeLights;
        std::vector<LightGpuData> m_lightData;
        LightAddresses m_lightAddresses;
        uint64_t m_shadowData{0};
        uint64_t m_sceneData{0};
        bool m_gathered{false};
        bool m_occlusionReady{false};
        bool m_contactShadowsReady{false};
        bool m_softSunReady{false};
        bool m_decalsReady{false};
        bool m_savesSurface{false};
        bool m_savesSoftReflection{false};
        bool m_savesSoftLight{false};
        bool m_raysReady{false};
        bool m_lightClustering{true};
        math::Vec2 m_jitter{0.0f};
        float m_textureBias{0.0f};
        bool m_streamsTextures{false};
        TextureNeeds m_textureNeeds;
        std::unique_ptr<TextureViewer> m_textureViewer;
        Stats m_stats;
        math::Vec3 m_ambientIlluminance{0.0f};
        float m_emissiveStrength{1.0f};
        DebugView m_debugView{DebugView::Lit};
        DetailLevel m_modelDetail{DetailLevel::Normal};
        DetailLevel m_farDetail{DetailLevel::Full};
        bool m_hasNewDetail{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_RENDERER_HPP
