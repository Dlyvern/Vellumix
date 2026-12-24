#include "tools/status_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "engine/scene_renderer.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/process.hpp"
#include "vellumix/platform/window.hpp"

#include <nlohmann/json.hpp>

namespace vlx::editor::tools
{
    namespace
    {
        template<typename Zone>
        nlohmann::json toJson(const std::vector<Zone>& zones)
        {
            nlohmann::json result = nlohmann::json::array();

            for(const Zone& zone : zones)
                result.push_back({{"name", zone.name}, {"ms", toNumber(zone.ms)}, {"depth", zone.depth}});

            return result;
        }
    } //namespace

    void addStatusTools(ToolRegistry& tools, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window)
    {
        tools.add({
            .name = "editor_status",
            .description = "Timings of the last frame (CPU and GPU zones in milliseconds), draw calls, visible objects, shadow casters, lights, process memory and window state. CPU frame time includes waiting: an unfocused editor deliberately runs at about 10 fps.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                const gpu::FrameStats& frame = renderGraph.getLastFrameStats();
                const engine::SceneRenderer::Stats& scene = sceneRenderer.getStats();
                const platform::ProcessMemory memory = platform::getProcessMemory();

                return toResult(
                {
                    {"window", {{"focused", window.isFocused()}, {"minimized", window.isMinimized()}}},
                    {"cpu", {{"frame_ms", toNumber(profiler.getLastFrameMs())}, {"zones", toJson(profiler.getLastFrame())}}},
                    {"gpu", {{"available", frame.gpuTimingAvailable}, {"frame_ms", toNumber(frame.gpuFrameMs)}, {"zones", toJson(frame.gpuZones)}}},
                    {"draw_calls", frame.drawCalls},
                    {"pipeline_binds", frame.pipelineBinds},
                    {"objects", scene.objects},
                    {"visible_objects", scene.visibleObjects},
                    {"shadow_casters", scene.shadowCasters},
                    {"lights", scene.lights},
                    {"visible_lights", scene.visibleLights},
                    {"process_memory_mb", memory.privateBytes / (1024 * 1024)}
                });
            }
        });
    }
} //namespace vlx::editor::tools
