#include "tools/performance_run.hpp"

#include "tools/json_convert.hpp"

#include "editor.hpp"
#include "editor_camera.hpp"
#include "viewport_capture.hpp"

#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/window.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace vlx::editor::tools
{
    PerformanceRun::PerformanceRun(Desc desc, std::unique_ptr<TestMode::Session> session, Editor& editor, EditorCamera& camera, const ViewportCapture& capture, const graph::RenderGraph& renderGraph, const core::CpuProfiler& profiler, const platform::Window& window) :
    m_desc(std::move(desc)), m_session(std::move(session)), m_editor(editor), m_camera(camera), m_capture(capture), m_renderGraph(renderGraph), m_profiler(profiler), m_window(window)
    {

    }

    std::optional<ToolResult> PerformanceRun::update()
    {
        if(m_window.isMinimized())
            return ToolResult::error("The editor is minimized, so nothing is rendered");

        if(!m_started)
        {
            m_started = true;
            beginView();
            return std::nullopt;
        }

        if(m_editor.isSharpeningTextures())
            return std::nullopt;

        const uint64_t drawn = m_capture.getDrawnFrames();

        if(std::exchange(m_waitsForTextures, false))
        {
            m_firstFrame = drawn;
            m_lastFrame = drawn;
            return std::nullopt;
        }

        if(drawn == m_lastFrame)
            return std::nullopt;

        m_lastFrame = drawn;

        const int64_t frame = static_cast<int64_t>(drawn - m_firstFrame) - 1 - m_desc.warmupFrames;
        record(frame);

        if(frame < static_cast<int64_t>(m_desc.sampleFrames) - 1 + gpu::CommandQueue::k_framesInFlight)
        {
            placeCamera(frame + 1);
            return std::nullopt;
        }

        m_results.push_back(summarizeView());

        if(++m_view < m_desc.views.size())
        {
            beginView();
            return std::nullopt;
        }

        const gpu::Extent2D viewport = m_editor.getViewportSize();

        return toResult(
        {
            {"width", viewport.width},
            {"height", viewport.height},
            {"columns", {"median", "p95", "max"}},
            {"warmup_frames", m_desc.warmupFrames},
            {"sample_frames", m_desc.sampleFrames},
            {"views", m_results}
        });
    }

    void PerformanceRun::beginView()
    {
        m_samples.assign(m_desc.sampleFrames, {});
        m_firstFrame = m_capture.getDrawnFrames();
        m_lastFrame = m_firstFrame;
        placeCamera(0);
        m_editor.sharpenTextures();
        m_waitsForTextures = true;
    }

    void PerformanceRun::placeCamera(int64_t frame)
    {
        const CameraView& view = m_desc.views[m_view];
        const float amount = std::clamp(static_cast<float>(frame) / static_cast<float>(m_desc.sampleFrames - 1), 0.0f, 1.0f);

        m_camera.getCamera() = view.end ? blend(view.camera, *view.end, amount) : view.camera;
    }

    void PerformanceRun::record(int64_t frame)
    {
        const int64_t count = static_cast<int64_t>(m_samples.size());
        const gpu::FrameStats& stats = m_renderGraph.getLastFrameStats();

        if(frame >= 0 && frame < count)
        {
            Sample& sample = m_samples[frame];
            sample.cpuMs = m_profiler.getLastFrameMs();
            sample.cpuZones = m_profiler.getLastFrame();
            sample.drawCalls = static_cast<float>(stats.drawCalls);
        }

        const int64_t timed = frame - gpu::CommandQueue::k_framesInFlight;

        if(timed >= 0 && timed < count)
        {
            Sample& sample = m_samples[timed];
            sample.gpuMs = stats.gpuFrameMs;
            sample.gpuZones = stats.gpuZones;
        }
    }

    nlohmann::json PerformanceRun::summarizeView() const
    {
        const std::vector<Series> cpuZones = collectZones(&Sample::cpuZones);
        const std::vector<Series> gpuZones = collectZones(&Sample::gpuZones);

        nlohmann::json view =
        {
            {"name", m_desc.views[m_view].name},
            {"cpu_frame", describe(collect(&Sample::cpuMs).values)},
            {"cpu_zones", describeZones(cpuZones)},
            {"draw_calls", describe(collect(&Sample::drawCalls).values)}
        };

        if(m_renderGraph.getLastFrameStats().gpuTimingAvailable)
        {
            view["gpu_frame"] = describe(collect(&Sample::gpuMs).values);
            view["gpu_zones"] = describeZones(gpuZones);
        }

        if(m_desc.slowestFrames > 0)
            view["slowest"] = describeSlowest(cpuZones, gpuZones);

        return view;
    }

    nlohmann::json PerformanceRun::describeSlowest(const std::vector<Series>& cpuZones, const std::vector<Series>& gpuZones) const
    {
        std::vector<size_t> order(m_samples.size());
        std::iota(order.begin(), order.end(), size_t{0});

        const size_t count = std::min<size_t>(m_desc.slowestFrames, order.size());
        std::partial_sort(order.begin(), order.begin() + count, order.end(), [this](size_t a, size_t b) { return m_samples[a].cpuMs > m_samples[b].cpuMs; });

        nlohmann::json result = nlohmann::json::array();

        for(size_t i = 0; i < count; ++i)
        {
            const Sample& sample = m_samples[order[i]];

            result.push_back(
            {
                {"frame", order[i]},
                {"cpu_ms", round(sample.cpuMs)},
                {"gpu_ms", round(sample.gpuMs)},
                {"cpu_slower_zones", describeSlowZones(cpuZones, order[i])},
                {"gpu_slower_zones", describeSlowZones(gpuZones, order[i])}
            });
        }

        return result;
    }

    nlohmann::json PerformanceRun::describeZones(const std::vector<Series>& zones) const
    {
        nlohmann::json result = nlohmann::json::array();

        for(const Series& zone : zones)
        {
            if(*std::max_element(zone.values.begin(), zone.values.end()) < m_desc.minZoneMs)
                continue;

            nlohmann::json row = describe(zone.values);
            row.insert(row.begin(), zone.name);
            result.push_back(std::move(row));
        }

        return result;
    }

    nlohmann::json PerformanceRun::describeSlowZones(const std::vector<Series>& zones, size_t frame) const
    {
        constexpr size_t k_maxZones = 6;

        std::vector<const Series*> slower;

        for(const Series& zone : zones)
        {
            if(zone.values[frame] - zone.median >= m_desc.minZoneMs)
                slower.push_back(&zone);
        }

        std::sort(slower.begin(), slower.end(), [frame](const Series* a, const Series* b) { return a->values[frame] - a->median > b->values[frame] - b->median; });
        slower.resize(std::min(slower.size(), k_maxZones));

        nlohmann::json result = nlohmann::json::array();

        for(const Series* zone : slower)
            result.push_back(nlohmann::json::array({zone->name, round(zone->values[frame]), round(zone->median)}));

        return result;
    }

    PerformanceRun::Series PerformanceRun::collect(float Sample::* value) const
    {
        Series series;

        for(const Sample& sample : m_samples)
            series.values.push_back(sample.*value);

        return series;
    }

    template<typename Zone>
    std::vector<PerformanceRun::Series> PerformanceRun::collectZones(std::vector<Zone> Sample::* zones) const
    {
        std::vector<Series> result;
        std::vector<std::string> path;

        for(size_t frame = 0; frame < m_samples.size(); ++frame)
        {
            for(const Zone& zone : m_samples[frame].*zones)
            {
                path.resize(std::min<size_t>(path.size(), zone.depth));
                path.push_back(path.empty() ? zone.name : path.back() + "/" + zone.name);

                auto series = std::find_if(result.begin(), result.end(), [&path](const Series& entry) { return entry.name == path.back(); });

                if(series == result.end())
                    series = result.insert(result.end(), Series{path.back(), std::vector<float>(m_samples.size())});

                series->values[frame] += zone.ms;
            }
        }

        for(Series& series : result)
            series.median = percentile(series.values, 0.5f);

        return result;
    }

    float PerformanceRun::percentile(std::vector<float> values, float share)
    {
        const size_t rank = static_cast<size_t>(std::ceil(share * static_cast<float>(values.size())));
        const auto chosen = values.begin() + (std::max<size_t>(rank, 1) - 1);
        std::nth_element(values.begin(), chosen, values.end());
        return *chosen;
    }

    double PerformanceRun::round(float ms)
    {
        return std::round(static_cast<double>(ms) * 1000.0) / 1000.0;
    }

    nlohmann::json PerformanceRun::describe(const std::vector<float>& values)
    {
        return nlohmann::json::array({round(percentile(values, 0.5f)), round(percentile(values, 0.95f)), round(percentile(values, 1.0f))});
    }
} //namespace vlx::editor::tools
