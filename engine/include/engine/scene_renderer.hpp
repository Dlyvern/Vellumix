#ifndef VLX_ENGINE_SCENE_RENDERER_HPP
#define VLX_ENGINE_SCENE_RENDERER_HPP

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/scene.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/frustum.hpp"

#include <array>
#include <cstdint>
#include <memory>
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
        LightCount
    };

    constexpr bool showsLighting(DebugView view)
    {
        return view == DebugView::Lit || view == DebugView::Cascades || view == DebugView::LightCount;
    }

    struct ShadowSettings
    {
        bool enabled{true};
        uint32_t resolution{2048};
        float distance{100.0f};
        float splitLambda{0.75f};
        float normalBias{1.0f};
        float filterRadius{1.0f};

        bool operator==(const ShadowSettings&) const = default;
    };

    class LightClusters;
    class SkyRenderer;
    struct LightBounds;

    class SceneRenderer
    {
    public:
        static std::unique_ptr<SceneRenderer> create(AssetStore& store, gpu::Format colorFormat, gpu::Format depthFormat);
        ~SceneRenderer();
        SceneRenderer(const SceneRenderer&) = delete;
        SceneRenderer& operator=(const SceneRenderer&) = delete;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle output);

        void setScene(Scene* scene);
        void setCamera(const Camera* camera);
        void setSky(const SkyRenderer* sky);

        graph::TargetHandle getDepthTarget() const;

        void render(gpu::CommandList& commands, Scene& scene, const Camera& camera);

        void setAmbientIlluminance(const math::Vec3& illuminance);
        const math::Vec3& getAmbientIlluminance() const;

        void setDebugView(DebugView view);
        DebugView getDebugView() const;

        void setShadowSettings(const ShadowSettings& settings);
        const ShadowSettings& getShadowSettings() const;

        void setLightClustering(bool enabled);
        bool isLightClustering() const;

        struct Stats
        {
            uint32_t objects{0};
            uint32_t visibleObjects{0};
            uint32_t shadowCasters{0};
            uint32_t lights{0};
            uint32_t visibleLights{0};
        };

        const Stats& getStats() const;

        static constexpr uint32_t k_cascadeCount = 4;

    private:
        struct ObjectData
        {
            math::Mat4 model;
            math::Vec4 normalMatrix[3];
        };

        struct MaterialGpuData
        {
            math::Vec4 baseColorFactor{1.0f};
            uint32_t baseColorTexture{0};
            uint32_t normalTexture{0};
            uint32_t ormTexture{0};
            float alphaCutoff{0.5f};
            float metallic{0.0f};
            float roughness{0.5f};
            float occlusionStrength{1.0f};
            float padding{0.0f};
        };

        struct LightGpuData
        {
            math::Vec3 position{0.0f};
            float range{0.0f};
            math::Vec3 intensity{0.0f};
            float coneScale{0.0f};
            math::Vec3 direction{0.0f, 0.0f, -1.0f};
            float coneOffset{1.0f};
        };

        struct LightAddresses
        {
            uint64_t lights{0};
            uint64_t clusters{0};
            uint64_t indices{0};
        };

        struct DrawItem
        {
            uint64_t sortKey{0};
            const Mesh* mesh{nullptr};
            uint32_t firstIndex{0};
            uint32_t indexCount{0};
            uint32_t materialIndex{0};
            uint32_t objectIndex{0};
        };

        struct ObjectInfo
        {
            math::AABB bounds;
            uint32_t firstItem{0};
            uint32_t itemCount{0};
        };

        explicit SceneRenderer(AssetStore& store);

        struct Sun
        {
            math::Vec3 direction{0.0f, 1.0f, 0.0f};
            math::Vec3 illuminance{0.0f};
            bool castShadow{false};
        };

        bool gatherScene(gpu::CommandList& commands, Scene& scene);
        uint32_t cullView(const math::Frustum& frustum);
        uint32_t getAtlasSize() const;
        uint32_t getMaterialIndex(MaterialId id);
        uint64_t writeSceneData(gpu::CommandList& commands, Scene& scene, const Camera& camera);
        void recordDrawList(gpu::CommandList& commands, const math::Mat4& viewProjection, uint64_t sceneData, const gpu::GraphicsPipelineDesc& opaque, const gpu::GraphicsPipelineDesc& masked);
        Sun findSun(Scene& scene);
        void gatherLights(Scene& scene, const Camera& camera);
        LightAddresses writeLights(gpu::CommandList& commands, const Camera& camera);
        void renderShadows(gpu::CommandList& commands, Scene& scene, const Camera& camera);
        void updateCascades(const Camera& camera, const math::Vec3& sunDirection);

        static bool sameDraw(const DrawItem& a, const DrawItem& b)
        {
            return (a.sortKey >> 63) == (b.sortKey >> 63) && a.mesh == b.mesh && a.firstIndex == b.firstIndex && a.indexCount == b.indexCount && a.materialIndex == b.materialIndex;
        }

        AssetStore& m_assets;
        Scene* m_scene{nullptr};
        const Camera* m_camera{nullptr};
        const SkyRenderer* m_sky{nullptr};
        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_output;
        graph::TargetHandle m_depth;
        graph::TargetHandle m_shadowAtlas;
        gpu::GraphicsPipelineDesc m_opaquePipeline;
        gpu::GraphicsPipelineDesc m_maskedPipeline;
        gpu::GraphicsPipelineDesc m_shadowOpaquePipeline;
        gpu::GraphicsPipelineDesc m_shadowMaskedPipeline;
        ShadowSettings m_shadowSettings;
        std::array<math::Mat4, k_cascadeCount> m_cascadeMatrices{};
        math::Vec4 m_cascadeSplits{0.0f};
        math::Vec4 m_cascadeTexelSizes{0.0f};
        bool m_shadowsRendered{false};
        bool m_gathered{false};
        uint64_t m_objectsAddress{0};
        uint64_t m_materialsAddress{0};
        std::vector<ObjectData> m_objects;
        std::vector<ObjectInfo> m_objectInfos;
        std::vector<DrawItem> m_objectItems;
        std::vector<DrawItem> m_drawItems;
        std::vector<MaterialGpuData> m_materials;
        std::vector<uint32_t> m_materialSlots;
        std::vector<LightGpuData> m_lights;
        std::vector<LightBounds> m_lightBounds;
        std::unique_ptr<LightClusters> m_lightClusters;
        bool m_lightClustering{true};
        Stats m_stats;
        math::Vec3 m_ambientIlluminance{1.0f};
        DebugView m_debugView{DebugView::Lit};
        bool m_warnedExtraSuns{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_RENDERER_HPP
