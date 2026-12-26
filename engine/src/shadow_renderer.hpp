#ifndef VLX_ENGINE_SHADOW_RENDERER_HPP
#define VLX_ENGINE_SHADOW_RENDERER_HPP

#include "draw_counters.hpp"
#include "draw_list.hpp"
#include "gpu_draw_list.hpp"
#include "render_scene.hpp"
#include "shadow_receivers.hpp"

#include "engine/camera.hpp"
#include "engine/shadow_settings.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/frustum.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class ShadowRenderer
    {
    public:
        static constexpr uint32_t k_cascadeCount = 4;
        static constexpr uint32_t k_localTilesX = 8;
        static constexpr uint32_t k_localTilesY = 4;
        static constexpr uint32_t k_localTileCount = k_localTilesX * k_localTilesY;

        struct Stats
        {
            uint32_t redrawnTiles{0};
            uint32_t shadowedLights{0};
            uint32_t shadowCastingLights{0};
        };

        struct TileRange
        {
            uint32_t first{0};
            uint32_t count{0};
        };

        static std::unique_ptr<ShadowRenderer> create(gpu::Device& device);

        void createTargets(graph::RenderGraph& graph);
        graph::TargetHandle getSunAtlas() const;
        graph::TargetHandle getLocalAtlas() const;
        graph::TargetHandle getWideSunMap() const;

        void setSettings(const ShadowSettings& settings);
        const ShadowSettings& getSettings() const;

        bool hasDrawnTiles() const;
        void markChanged(std::span<const math::AABB> sceneChanges);

        void update(const Camera& camera, const RenderSun& sun, std::span<const RenderLight> lights, size_t visibleLights, float wideSunRadius);
        void findReceivers(gpu::CommandList& commands, const Camera& camera, const SceneDepth& depth, uint64_t shadowData);
        void addSunViews(GpuDrawList& drawList, const DrawCounters& counters, const math::Vec3& sunDirection);
        void renderSun(gpu::CommandList& commands, const RenderScene& scene, const GpuDrawList& drawList);
        void renderWideSun(gpu::CommandList& commands, const RenderScene& scene, const GpuDrawList& drawList);
        void renderLocal(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, const DrawCounters& counters);
        uint64_t writeData(gpu::CommandList& commands) const;

        TileRange getTiles(size_t light) const;

        const Stats& getStats() const;

    private:
        struct TileKey
        {
            EntityId light;
            LightType type{LightType::Point};
            uint32_t face{0};

            bool operator==(const TileKey&) const = default;
        };

        struct Tile
        {
            TileKey key;
            math::Mat4 matrix{1.0f};
            math::Vec3 position{0.0f};
            float texelPerMetre{0.0f};
            uint32_t slot{0};
            bool needed{true};
        };

        struct TileSlot
        {
            TileKey key;
            math::Mat4 matrix{1.0f};
            uint64_t lastUsed{0};
            bool drawn{false};
        };

        ShadowRenderer() = default;

        uint32_t getSunAtlasSize() const;
        gpu::Extent2D getLocalAtlasExtent() const;
        float getNormalBias() const;
        void assignTiles(const Camera& camera, std::span<const RenderLight> lights, size_t visibleLights);
        void addTile(const RenderLight& light, uint32_t face, const math::Vec3& direction, float halfAngle, const math::Frustum& view);
        void assignSlots();
        bool isOutdated(const Tile& tile) const;
        bool renderTiles(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, std::span<const Tile> tiles, uint64_t counter);
        void forgetTiles();
        gpu::Rect2D getLocalRect(uint32_t slot) const;
        void updateCascades(const Camera& camera, const math::Vec3& sunDirection);
        math::Frustum makeCascadeSlice(const Camera& camera, uint32_t cascade) const;
        void updateWideSun(const Camera& camera, const RenderSun& sun, float radius);

        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_sunAtlas;
        graph::TargetHandle m_localAtlas;
        graph::TargetHandle m_wideSunMap;
        MeshPipelines m_sunPipelines;
        MeshPipelines m_localPipelines;
        ShadowSettings m_settings;
        Stats m_stats;

        std::array<math::Mat4, k_cascadeCount> m_cascadeMatrices{};
        std::array<math::Frustum, k_cascadeCount> m_cascadeCasterFrustums{};
        std::array<uint32_t, k_cascadeCount> m_cascadeViews{};
        math::Vec4 m_cascadeSplits{0.0f};
        math::Vec4 m_cascadeTexelSizes{0.0f};
        bool m_sunActive{false};
        std::unique_ptr<ShadowReceivers> m_receivers;
        bool m_receiversFound{false};

        math::Mat4 m_wideSunMatrix{1.0f};
        float m_wideSunTexelSize{0.0f};
        uint32_t m_wideSunView{0};
        bool m_wideSunActive{false};

        std::array<TileSlot, k_localTileCount> m_slots{};
        gpu::TextureHandle m_drawnAtlas;
        uint64_t m_frame{0};
        std::vector<Tile> m_tiles;
        std::vector<Tile> m_outdatedTiles;
        std::vector<TileRange> m_lightTiles;
        std::vector<uint32_t> m_ranking;
        bool m_localAtlasNeeded{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SHADOW_RENDERER_HPP
