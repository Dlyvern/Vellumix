#ifndef VLX_EDITOR_TOOLS_PERFORMANCE_RUN_HPP
#define VLX_EDITOR_TOOLS_PERFORMANCE_RUN_HPP

#include "camera_view.hpp"
#include "test_mode.hpp"
#include "tool_result.hpp"

#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/stats.hpp"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class Editor;
    class EditorCamera;
    class ViewportCapture;
}

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::platform
{
    class Window;
}

namespace vlx::editor::tools
{
    class PerformanceRun
    {
    public:
        struct Desc
        {
            std::vector<CameraView> views;
            uint32_t warmupFrames{60};
            uint32_t sampleFrames{200};
            uint32_t slowestFrames{3};
            float minZoneMs{0.05f};
        };

        PerformanceRun(Desc desc, std::unique_ptr<TestMode::Session> session, Editor& editor, EditorCamera& camera, const ViewportCapture& capture, const graph::RenderGraph& renderGraph, const core::CpuProfiler& profiler, const platform::Window& window);

        std::optional<ToolResult> update();

    private:
        struct Sample
        {
            float cpuMs{0.0f};
            float gpuMs{0.0f};
            float drawCalls{0.0f};
            std::vector<core::CpuZoneStats> cpuZones;
            std::vector<gpu::GpuZoneStats> gpuZones;
        };

        struct Series
        {
            std::string name;
            std::vector<float> values;
            float median{0.0f};
        };

        void beginView();
        void placeCamera(int64_t frame);
        void record(int64_t frame);

        nlohmann::json summarizeView() const;
        nlohmann::json describeSlowest(const std::vector<Series>& cpuZones, const std::vector<Series>& gpuZones) const;
        nlohmann::json describeZones(const std::vector<Series>& zones) const;
        nlohmann::json describeSlowZones(const std::vector<Series>& zones, size_t frame) const;

        Series collect(float Sample::* value) const;

        template<typename Zone>
        std::vector<Series> collectZones(std::vector<Zone> Sample::* zones) const;

        static float percentile(std::vector<float> values, float share);
        static double round(float ms);
        static nlohmann::json describe(const std::vector<float>& values);

        Desc m_desc;
        std::unique_ptr<TestMode::Session> m_session;
        Editor& m_editor;
        EditorCamera& m_camera;
        const ViewportCapture& m_capture;
        const graph::RenderGraph& m_renderGraph;
        const core::CpuProfiler& m_profiler;
        const platform::Window& m_window;

        bool m_started{false};
        bool m_waitsForTextures{false};
        size_t m_view{0};
        uint64_t m_firstFrame{0};
        uint64_t m_lastFrame{0};
        std::vector<Sample> m_samples;
        nlohmann::json m_results = nlohmann::json::array();
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_PERFORMANCE_RUN_HPP
