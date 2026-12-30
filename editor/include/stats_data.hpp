#ifndef VLX_EDITOR_STATS_DATA_HPP
#define VLX_EDITOR_STATS_DATA_HPP

#include "frame_timer.hpp"
#include "zone_averager.hpp"

#include "engine/scene.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/texture_streaming.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/stats.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/process.hpp"

#include <chrono>
#include <cstdint>

namespace vlx::engine
{
    class ModelLoader;
}

namespace vlx::editor
{
    class StatsData
    {
    public:
        struct Values
        {
            gpu::FrameStats frame;
            gpu::MemoryStats memory;
            platform::ProcessMemory process;
            engine::SceneRenderer::Stats rendering;
            engine::TextureStreamingStats textures;
            float cpuWorkMs{0.0f};
            float waitMs{0.0f};
            uint32_t entityCount{0};
            uint32_t staticMeshCount{0};
        };

        StatsData(const gpu::Device& device, const graph::RenderGraph& renderGraph, const core::CpuProfiler& profiler, const engine::ModelLoader& models);

        void setScene(engine::Scene* scene);
        void setSceneRenderer(const engine::SceneRenderer* sceneRenderer);

        void tick(bool record);
        void resetFrameTimes();
        bool refresh();

        const Values& getValues() const;
        const FrameTimer& getTimer() const;
        const ZoneAverager<core::CpuZoneStats>& getCpuZones() const;
        const ZoneAverager<gpu::GpuZoneStats>& getGpuZones() const;

    private:
        using Clock = std::chrono::steady_clock;

        const gpu::Device& m_device;
        const graph::RenderGraph& m_renderGraph;
        const core::CpuProfiler& m_profiler;
        const engine::ModelLoader& m_models;
        engine::Scene* m_scene{nullptr};
        const engine::SceneRenderer* m_sceneRenderer{nullptr};

        Values m_values;
        FrameTimer m_timer;
        ZoneAverager<core::CpuZoneStats> m_cpuZones;
        ZoneAverager<gpu::GpuZoneStats> m_gpuZones;
        Clock::time_point m_lastRefresh;
        bool m_refreshed{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_STATS_DATA_HPP
