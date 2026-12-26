#ifndef VLX_ENGINE_SCENE_RENDERER_HPP
#define VLX_ENGINE_SCENE_RENDERER_HPP

#include "engine/ambient_occlusion_settings.hpp"
#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/detail_level.hpp"
#include "engine/probe_settings.hpp"
#include "engine/reflection_settings.hpp"
#include "engine/scene.hpp"
#include "engine/shadow_settings.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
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
        MirrorRays
    };

    constexpr bool showsLighting(DebugView view)
    {
        return view == DebugView::Lit || view == DebugView::Cascades || view == DebugView::LightCount || view == DebugView::Reflections || view == DebugView::MirrorRays;
    }

    class AmbientOcclusion;
    class DrawCounters;
    class GpuDrawList;
    class LightClusters;
    class ObjectMotion;
    class ProbeRenderer;
    class Reflections;
    class RenderScene;
    class ShadowRenderer;
    class SkyRenderer;
    struct LightBounds;
    struct ScenePipelines;
    struct RenderLight;

    class SceneRenderer
    {
    public:
        static std::unique_ptr<SceneRenderer> create(gpu::Device& device, AssetStore& store, gpu::Format colorFormat, gpu::Format depthFormat);
        ~SceneRenderer();
        SceneRenderer(const SceneRenderer&) = delete;
        SceneRenderer& operator=(const SceneRenderer&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle output);
        void addReflectionPass(graph::RenderGraph& graph, graph::TargetHandle motion);
        void addObjectMotionPass(graph::RenderGraph& graph, graph::TargetHandle motion);

        void setScene(Scene* scene);
        void setCamera(const Camera* camera);
        void setSky(SkyRenderer* sky);

        void setJitter(const math::Vec2& pixels);
        const math::Vec2& getJitter() const;

        void setTextureBias(float bias);
        float getTextureBias() const;

        void setObjectMotion(bool enabled);
        bool isObjectMotion() const;

        bool usesReflections() const;

        void resetHistory();

        graph::TargetHandle getDepthTarget() const;

        void setAmbientIlluminance(const math::Vec3& illuminance);
        const math::Vec3& getAmbientIlluminance() const;

        void setEmissiveStrength(float strength);
        float getEmissiveStrength() const;

        void setDebugView(DebugView view);
        DebugView getDebugView() const;

        void setModelDetail(DetailLevel detail);
        DetailLevel getModelDetail() const;

        void setShadowSettings(const ShadowSettings& settings);
        const ShadowSettings& getShadowSettings() const;

        void setProbeSettings(const ProbeSettings& settings);
        const ProbeSettings& getProbeSettings() const;

        void setAmbientOcclusionSettings(const AmbientOcclusionSettings& settings);
        const AmbientOcclusionSettings& getAmbientOcclusionSettings() const;

        void setReflectionSettings(const ReflectionSettings& settings);
        const ReflectionSettings& getReflectionSettings() const;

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
            uint64_t probeMemoryBytes{0};
            uint64_t probeCacheBytes{0};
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

        SceneRenderer(gpu::Device& device, AssetStore& store);

        void gather(gpu::CommandList& commands);
        void readDrawCounters();
        math::Vec2 getScreenShift() const;
        math::Mat4 getJitteredViewProjection(const Camera& camera) const;
        void cull(gpu::CommandList& commands, const Camera& camera);
        void cullSunShadows(gpu::CommandList& commands, const Camera& camera);
        bool usesAmbientOcclusion() const;
        void renderDepth(gpu::CommandList& commands, const Camera& camera);
        void renderAmbientOcclusion(gpu::CommandList& commands);
        void renderScene(gpu::CommandList& commands);
        void drawObjects(gpu::CommandList& commands, const Camera& camera, bool savesSurface);
        void renderObjectMotion(gpu::CommandList& commands, graph::TargetHandle motion);
        void chooseLights(const Camera& camera);
        void fillLightData();
        LightAddresses writeLights(gpu::CommandList& commands, const Camera& camera);
        uint64_t writeSceneData(gpu::CommandList& commands, const Camera& camera);

        AssetStore& m_assets;
        Scene* m_scene{nullptr};
        const Camera* m_camera{nullptr};
        SkyRenderer* m_sky{nullptr};
        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_output;
        graph::TargetHandle m_depth;
        std::unique_ptr<ShadowRenderer> m_shadows;
        std::unique_ptr<ProbeRenderer> m_probes;
        uint64_t m_probeData{0};
        std::unique_ptr<AmbientOcclusion> m_ambientOcclusion;
        std::unique_ptr<Reflections> m_reflections;
        std::unique_ptr<RenderScene> m_renderScene;
        std::unique_ptr<GpuDrawList> m_drawList;
        std::unique_ptr<GpuDrawList> m_sunDrawList;
        std::unique_ptr<GpuDrawList> m_tileDrawList;
        std::unique_ptr<DrawCounters> m_drawCounters;
        uint32_t m_cameraView{0};
        std::unique_ptr<ObjectMotion> m_objectMotion;
        std::optional<uint32_t> m_movedView;
        bool m_objectMotionEnabled{false};
        std::unique_ptr<ScenePipelines> m_pipelines;
        std::unique_ptr<LightClusters> m_lightClusters;
        std::vector<RenderLight> m_lights;
        std::vector<LightBounds> m_visibleBounds;
        std::vector<uint32_t> m_probeLights;
        std::vector<LightGpuData> m_lightData;
        LightAddresses m_lightAddresses;
        uint64_t m_shadowData{0};
        bool m_gathered{false};
        bool m_occlusionReady{false};
        bool m_surfaceReady{false};
        bool m_lightClustering{true};
        math::Vec2 m_jitter{0.0f};
        float m_textureBias{0.0f};
        Stats m_stats;
        math::Vec3 m_ambientIlluminance{0.0f};
        float m_emissiveStrength{1.0f};
        DebugView m_debugView{DebugView::Lit};
        DetailLevel m_modelDetail{DetailLevel::Normal};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_RENDERER_HPP
