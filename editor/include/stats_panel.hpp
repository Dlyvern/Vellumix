#ifndef VLX_EDITOR_STATS_PANEL_HPP
#define VLX_EDITOR_STATS_PANEL_HPP

#include "frame_timer.hpp"
#include "zone_averager.hpp"

#include "engine/scene.hpp"
#include "engine/scene_renderer.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/stats.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/process.hpp"

#include <chrono>

namespace vlx::editor
{
    class StatsPanel
    {
    public:
        StatsPanel(gpu::Device& device, graph::RenderGraph& renderGraph, const core::CpuProfiler& profiler);

        void setScene(engine::Scene* scene);
        void setSceneRenderer(const engine::SceneRenderer* sceneRenderer);

        void tick(bool record);
        void resetFrameTimes();
        void draw(bool* open);

    private:
        using Clock = std::chrono::steady_clock;

        void refresh();
        void drawFrameGraph();
        void drawCpu();
        void drawGpu();
        void drawMemory();
        void drawRendering();
        void drawScene();

        gpu::Device& m_device;
        graph::RenderGraph& m_renderGraph;
        const core::CpuProfiler& m_profiler;
        engine::Scene* m_scene{nullptr};
        const engine::SceneRenderer* m_sceneRenderer{nullptr};
        engine::SceneRenderer::Stats m_sceneStats;

        FrameTimer m_timer;
        Clock::time_point m_lastRefresh;
        bool m_refreshed{false};

        gpu::FrameStats m_frame;
        gpu::MemoryStats m_memory;
        platform::ProcessMemory m_process;
        float m_cpuWorkMs{0.0f};
        float m_waitMs{0.0f};
        uint32_t m_entityCount{0};
        uint32_t m_staticMeshCount{0};

        ZoneAverager<core::CpuZoneStats> m_cpuZones;
        ZoneAverager<gpu::GpuZoneStats> m_gpuZones;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_STATS_PANEL_HPP
