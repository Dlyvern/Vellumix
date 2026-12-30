#include "stats_data.hpp"

#include "engine/components/static_mesh.hpp"
#include "engine/model_loader.hpp"

#include <algorithm>

namespace vlx::editor
{
    namespace
    {
        constexpr std::chrono::milliseconds k_refreshInterval{250};
    } //namespace

    StatsData::StatsData(const gpu::Device& device, const graph::RenderGraph& renderGraph, const core::CpuProfiler& profiler, const engine::ModelLoader& models) : m_device(device), m_renderGraph(renderGraph), m_profiler(profiler), m_models(models)
    {

    }

    void StatsData::setScene(engine::Scene* scene)
    {
        m_scene = scene;
    }

    void StatsData::setSceneRenderer(const engine::SceneRenderer* sceneRenderer)
    {
        m_sceneRenderer = sceneRenderer;
    }

    void StatsData::tick(bool record)
    {
        m_timer.tick(record);

        if(!record)
            return;

        if(m_profiler.getLastFrameMs() > 0.0f)
            m_cpuZones.add(m_profiler.getLastFrameMs(), m_profiler.getLastFrame());

        const gpu::FrameStats& frame = m_renderGraph.getLastFrameStats();

        if(frame.gpuTimingAvailable && frame.gpuFrameMs > 0.0f)
            m_gpuZones.add(frame.gpuFrameMs, frame.gpuZones);
    }

    void StatsData::resetFrameTimes()
    {
        m_timer.reset();
    }

    bool StatsData::refresh()
    {
        const auto now = Clock::now();

        if(m_refreshed && now - m_lastRefresh < k_refreshInterval)
            return false;

        m_lastRefresh = now;
        m_refreshed = true;

        m_timer.refresh();
        m_cpuZones.resolve();
        m_gpuZones.resolve();

        m_values.frame = m_renderGraph.getLastFrameStats();
        m_values.memory = m_device.getMemoryStats();
        m_values.process = platform::getProcessMemory();
        m_values.textures = m_models.getTextureStreamingStats();
        m_values.rendering = m_sceneRenderer ? m_sceneRenderer->getStats() : engine::SceneRenderer::Stats{};

        m_values.waitMs = m_values.frame.fenceWaitMs + m_values.frame.acquireWaitMs + m_values.frame.presentWaitMs;
        m_values.cpuWorkMs = std::max(m_timer.getSample(0) - m_values.waitMs, 0.0f);

        m_values.entityCount = 0;
        m_values.staticMeshCount = 0;

        if(!m_scene)
            return true;

        m_values.entityCount = m_scene->getEntityCount();
        m_scene->each<engine::components::StaticMesh>([this](engine::Entity, engine::components::StaticMesh&)
        {
            ++m_values.staticMeshCount;
        });

        return true;
    }

    const StatsData::Values& StatsData::getValues() const
    {
        return m_values;
    }

    const FrameTimer& StatsData::getTimer() const
    {
        return m_timer;
    }

    const ZoneAverager<core::CpuZoneStats>& StatsData::getCpuZones() const
    {
        return m_cpuZones;
    }

    const ZoneAverager<gpu::GpuZoneStats>& StatsData::getGpuZones() const
    {
        return m_gpuZones;
    }
} //namespace vlx::editor
