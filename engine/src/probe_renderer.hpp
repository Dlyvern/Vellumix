#ifndef VLX_ENGINE_PROBE_RENDERER_HPP
#define VLX_ENGINE_PROBE_RENDERER_HPP

#include "detail_limit.hpp"
#include "gpu_draw_list.hpp"
#include "look_pipelines.hpp"
#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_fill.hpp"
#include "probe_fill_result.hpp"
#include "probe_grids.hpp"
#include "probe_index.hpp"
#include "probe_light.hpp"
#include "probe_light_readback.hpp"
#include "probe_placement.hpp"
#include "probe_readback.hpp"
#include "probe_tour.hpp"
#include "program_pipelines.hpp"
#include "render_scene.hpp"
#include "world_gaps.hpp"
#include "world_look.hpp"

#include "engine/camera.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/probe_fill_status.hpp"
#include "engine/probe_settings.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace vlx::core
{
    class ThreadPool;
}

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class ProbeStorage;

    class ProbeRenderer
    {
    public:
        static constexpr float k_viewDistance = 200.0f;

        struct Stats
        {
            uint32_t probes{0};
            uint32_t readyProbes{0};
            uint32_t looks{0};
            uint32_t restores{0};
            uint32_t cachedProbes{0};
            uint32_t savedProbes{0};
            uint64_t memoryBytes{0};
            uint64_t cacheBytes{0};
            uint64_t savedBytes{0};
        };

        static std::unique_ptr<ProbeRenderer> create(gpu::Device& device, core::ThreadPool& threadPool, gpu::Format colorFormat, gpu::Format depthFormat);
        void preparePipelines(gpu::Device& device) const;
        void addPipelines(LookPipelines& looks) const;

        void createTargets(graph::RenderGraph& graph);

        void setSettings(const ProbeSettings& settings);
        const ProbeSettings& getSettings() const;

        void setLightProbes(const std::optional<components::LightProbes>& lightProbes);
        bool isActive() const;

        void setLighting(const ProbeLighting& lighting);
        const ProbeLighting& getLighting() const;

        void setSceneBounds(const std::optional<math::AABB>& bounds);
        void setWaiting(bool waiting);
        void setGaps(WorldGaps gaps);
        math::AABB getArea() const;
        void setStorage(ProbeStorage* storage);
        void forget(std::span<const math::AABB> changedObjects);
        void forgetPictures();

        void savePictures(const WorldLook& scene);
        bool wantsToSaveSettled() const;
        void saveSettled(const WorldLook& scene);

        void startSceneFill(const math::Vec3& viewer, const SceneLook& scene);
        void stopSceneFill();
        const ProbeFillStatus& getFillStatus() const;

        bool isTouring() const;
        std::optional<math::Vec3> getTourStop() const;

        void update(const Camera& camera, std::span<const math::AABB> sceneChanges);
        float getSunShadowRadius() const;
        bool isNear(const LightBounds& bounds) const;

        void fill(gpu::CommandList& commands, const RenderScene& scene, const ScenePrograms& programs, const Camera& camera, uint64_t sceneData, GpuDrawList& drawList, uint64_t counter);
        uint64_t writeData(gpu::CommandList& commands) const;
        void drawProbes(gpu::CommandList& commands, const Camera& camera, uint64_t data) const;

        const Stats& getStats() const;

    private:
        static constexpr uint32_t k_surfaceCount = ProbeReadback::k_surfaceCount;

        using SurfaceTargets = std::array<graph::TargetHandle, k_surfaceCount>;

        struct TileGpuData
        {
            math::Vec3 position{0.0f};
            float blend{1.0f};
            uint32_t slot{0};
            float maxDistance{0.0f};
            uint64_t pictures{0};
            uint32_t hasGlow{0};
            uint32_t padding{0};
            uint64_t light{0};
        };

        struct LookGpuData
        {
            math::Vec3 position{0.0f};
            float padding{0.0f};
            uint64_t boxValues{0};
            GroundGpuData ground;
            uint64_t end{0};
        };

        enum class TourStep
        {
            Restore,
            Relight,
            Read,
            Return
        };

        struct TargetCounts
        {
            uint32_t looks{0};
            uint32_t relights{0};
            uint32_t lights{0};

            bool operator==(const TargetCounts&) const = default;
        };

        struct FillPush
        {
            uint64_t tiles{0};
            uint32_t targetSize[2]{};
            uint32_t tileSize[2]{};
            uint32_t targetColumns{1};
            uint32_t targetBySlot{0};
            uint32_t sourceColumns{1};
            uint32_t sourceBySlot{0};
            uint32_t sources[k_surfaceCount]{};
            uint32_t detail{0};
            uint64_t scene{0};
            float bounceStrength{1.0f};
            float glowStrength{1.0f};
            uint32_t manyBounces{0};
        };

        ProbeRenderer(gpu::Device& device, core::ThreadPool& threadPool);

        double getTime() const;
        void mergeChanges();
        void resetGrids();
        void resizeTargets();
        gpu::Extent2D getBlockExtent(uint32_t columns, uint32_t count) const;
        bool hasTargets() const;

        size_t getPictureWords() const;
        uint32_t getLookCount() const;
        uint32_t getRelightCount() const;
        uint32_t getRestoreCount(const gpu::CommandList& commands) const;
        TargetCounts getTargetCounts() const;

        ProbeKind getPictureKind() const;
        const ProbeIndex* findSaved() const;
        void loadPictures(const math::Vec3& viewer);
        bool isMemoryTight() const;

        void updateSceneFill(const math::Vec3& viewer);
        void endSceneFill(ProbeFillStatus::State state, const math::Vec3& viewer);
        void chooseFillPlaces();
        bool makeRoomForFill();

        void startTour(std::span<const ProbeCell> cells, const math::Vec3& viewer);
        void continueTour(bool restores);
        void chooseRelights(bool restores);

        void chooseSettledLights();
        void chooseTourLights();
        void addLightPlace(uint32_t probe);

        TileGpuData makeTile(uint32_t probe) const;
        const ProbeLight* findSavedLight(uint32_t probe) const;
        void receive(const ProbeReadback::Look& look, std::span<const uint32_t> pictures);
        void receiveFilled(const ProbeReadback::Look& look, std::span<const uint32_t> pictures);
        size_t restore(gpu::CommandList& commands, TileGpuData* tiles);
        DetailLimit getDetailLimit(const math::Vec3& viewer) const;
        void measureLooks(const gpu::CommandList& commands);
        const LightBlockers& countBlockers(const RenderScene& scene, const math::Vec3& position);
        double getExpectedMs(uint64_t triangles) const;
        uint64_t limitLooks(const RenderScene& scene);
        void look(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, uint64_t counter);
        bool lookFrom(gpu::CommandList& commands, const RenderScene& scene, GpuDrawList& drawList, uint64_t counter, size_t firstLook, size_t count);
        void remember(gpu::CommandList& commands, uint64_t tiles);
        void restoreLight(gpu::CommandList& commands, uint64_t tiles, size_t count);
        void save(gpu::CommandList& commands);
        void relight(gpu::CommandList& commands, uint64_t sceneData, uint64_t tiles);
        void saveLight(gpu::CommandList& commands);

        FillPush makePush(graph::TargetHandle target, uint64_t tiles) const;
        void drawTiles(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, const FillPush& push, size_t count) const;
        bool beginTargets(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets, bool clear) const;
        void endTargets(gpu::CommandList& commands, std::span<const graph::TargetHandle> targets) const;

        core::ThreadPool& m_threadPool;
        graph::RenderGraph* m_graph{nullptr};

        SurfaceTargets m_lookTargets;
        graph::TargetHandle m_lookDepth;
        graph::TargetHandle m_radiance;

        SurfaceTargets m_surfaces;
        graph::TargetHandle m_distance;
        graph::TargetHandle m_irradiance;
        graph::TargetHandle m_skyVisibility;
        graph::TargetHandle m_reflection;
        graph::TargetHandle m_reflectionSky;
        graph::TargetHandle m_savedLight;

        ProgramPipelines m_lookPipelines;
        gpu::GraphicsPipelineDesc m_storePipeline;
        gpu::GraphicsPipelineDesc m_restorePipeline;
        gpu::GraphicsPipelineDesc m_restoreLightPipeline;
        gpu::GraphicsPipelineDesc m_saveLightPipeline;
        gpu::GraphicsPipelineDesc m_distancePipeline;
        gpu::GraphicsPipelineDesc m_relightPipeline;
        gpu::GraphicsPipelineDesc m_irradiancePipeline;
        gpu::GraphicsPipelineDesc m_reflectionPipeline;
        gpu::GraphicsPipelineDesc m_ballPipeline;

        ProbeSettings m_wantedSettings;
        ProbeSettings m_settings;
        components::LightProbes m_lightProbes;
        ProbeLighting m_lighting;
        bool m_active{false};
        bool m_waiting{false};

        ProbeGrids m_grids;
        WorldGaps m_gaps;
        ProbeCache m_cache;
        ProbeStorage* m_storage{nullptr};
        std::vector<ProbeWish> m_wishes;
        double m_saveTime{0.0};
        ProbePlacement m_placement;
        ProbeReadback m_readback;
        Stats m_stats;

        ProbeFill m_sceneFill;
        ProbeFillStatus m_fillStatus;
        std::optional<ProbeFillResult> m_fillResult;
        std::vector<ProbeFill::Place> m_fillPlaces;
        bool m_memoryFull{false};

        ProbeTour m_tour;
        TourStep m_tourStep{TourStep::Restore};
        uint32_t m_tourRelights{0};
        std::vector<ProbeCell> m_tourCells;
        ProbeFillStatus::State m_stateAfterTour{ProbeFillStatus::State::Idle};

        ProbeLightReadback m_lightReadback;
        std::vector<ProbeLightReadback::Place> m_lightPlaces;
        std::vector<uint32_t> m_probesToSave;
        uint32_t m_lightCursor{0};
        double m_lightBudget{0.0};
        double m_lightSaveTime{0.0};
        ProbeLighting m_steadyLighting;
        double m_lightingTime{0.0};

        std::vector<uint32_t> m_looks;
        std::vector<uint32_t> m_restores;
        std::vector<uint32_t> m_relights;
        std::vector<ProbeReadback::Look> m_lookPlaces;
        TargetCounts m_targetCounts;
        std::vector<math::Mat4> m_lookMatrices;
        std::vector<math::AABB> m_changes;
        uint32_t m_columns{1};
        LightBlockers m_countedBlockers;
        std::optional<math::Vec3> m_countedPosition;
        double m_lookMs{0.0};
        double m_lookTriangles{0.0};
        double m_lookBudgetMs{0.0};
        double m_time{0.0};
        double m_changeTime{0.0};
        bool m_filled{false};
        bool m_hasLight{false};
        std::chrono::steady_clock::time_point m_start{std::chrono::steady_clock::now()};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_RENDERER_HPP
