#include "tools/status_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor.hpp"

#include "engine/scene_renderer.hpp"
#include "vellumix/core/profiler.hpp"
#include "vellumix/gpu/device.hpp"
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

    void addStatusTools(ToolRegistry& tools, const gpu::Device& device, const Editor& editor, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window)
    {
        tools.add({
            .name = "editor_status",
            .description = "Timings of the last frame (CPU and GPU zones in milliseconds), draw calls, visible objects, shadow casters, lights, light probes, video memory, process memory, viewport size in pixels and window state. CPU frame time includes waiting: an unfocused editor deliberately runs at about 10 fps, use performance_measure for speed. frame_memory is what the last frame used of the per-frame buffer for shader data. video_memory used is what this editor holds, budget what the system lets it have. streamed_textures are the textures of models: loaded is in video memory now, full is what they would take with texture_streaming off. graphics_card is the card in use and every card that could be used: pass one of these names to editor_launch as gpu to test on another one.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                const gpu::FrameStats& frame = renderGraph.getLastFrameStats();
                const engine::SceneRenderer::Stats& scene = sceneRenderer.getStats();
                const platform::ProcessMemory memory = platform::getProcessMemory();
                const engine::TextureStreamingStats& textures = editor.getTextureStreamingStats();
                const gpu::Extent2D viewport = editor.getViewportSize();

                uint64_t videoMemoryUsed = 0;
                uint64_t videoMemoryBudget = 0;

                for(const gpu::MemoryHeapStats& heap : device.getMemoryStats().heaps)
                {
                    if(!heap.deviceLocal)
                        continue;

                    videoMemoryUsed += heap.usage;
                    videoMemoryBudget += heap.budget;
                }

                return toResult(
                {
                    {"window", {{"focused", window.isFocused()}, {"minimized", window.isMinimized()}}},
                    {"viewport", {{"width", viewport.width}, {"height", viewport.height}}},
                    {"cpu", {{"frame_ms", toNumber(profiler.getLastFrameMs())}, {"zones", toJson(profiler.getLastFrame())}}},
                    {"graphics_card", {{"used", device.getGpuName()}, {"all", device.getGpuNames()}}},
                    {"gpu", {{"available", frame.gpuTimingAvailable}, {"frame_ms", toNumber(frame.gpuFrameMs)}, {"zones", toJson(frame.gpuZones)}}},
                    {"draw_calls", frame.drawCalls},
                    {"pipeline_binds", frame.pipelineBinds},
                    {"objects", scene.objects},
                    {"visible_objects", scene.visibleObjects},
                    {"shadow_casters", scene.shadowCasters},
                    {"lights", scene.lights},
                    {"visible_lights", scene.visibleLights},
                    {"shadowed_lights", scene.shadowedLights},
                    {"shadow_casting_lights", scene.shadowCastingLights},
                    {"local_shadow_casters", scene.localShadowCasters},
                    {"probes", scene.probes},
                    {"ready_probes", scene.readyProbes},
                    {"probe_looks", scene.probeLooks},
                    {"probe_restores", scene.probeRestores},
                    {"probe_memory_mb", scene.probeMemoryBytes / (1024 * 1024)},
                    {"probes_remembered", scene.cachedProbes},
                    {"probe_picture_memory_mb", scene.probeCacheBytes / (1024 * 1024)},
                    {"probes_saved", scene.savedProbes},
                    {"probe_disk_mb", scene.savedProbeBytes / (1024 * 1024)},
                    {"probe_fill", toJson(sceneRenderer.getProbeFillStatus())},
                    {"streamed_textures",
                    {
                        {"count", textures.textures},
                        {"loading", textures.waiting},
                        {"loaded_mb", textures.loadedBytes / (1024 * 1024)},
                        {"full_mb", textures.fullBytes / (1024 * 1024)},
                        {"limit_mb", textures.memoryLimit / (1024 * 1024)}
                    }},
                    {"video_memory_mb", {{"used", videoMemoryUsed / (1024 * 1024)}, {"budget", videoMemoryBudget / (1024 * 1024)}}},
                    {"frame_memory_kb", {{"used", frame.frameMemoryUsed / 1024}, {"peak", frame.frameMemoryPeak / 1024}, {"capacity", frame.frameMemoryCapacity / 1024}}},
                    {"process_memory_mb", memory.privateBytes / (1024 * 1024)}
                });
            }
        });
    }
} //namespace vlx::editor::tools
