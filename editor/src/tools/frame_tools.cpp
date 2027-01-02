#include "tools/frame_tools.hpp"

#include "tools/camera_view.hpp"
#include "tools/frame_wait.hpp"
#include "tools/json_convert.hpp"
#include "tools/performance_run.hpp"
#include "tools/test_mode.hpp"
#include "tools/tool_registry.hpp"

#include "editor_camera.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

namespace vlx::editor::tools
{
    void addFrameTools(ToolRegistry& tools, TestMode& testMode, Editor& editor, EditorCamera& camera, const ViewportCapture& capture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window)
    {
        tools.add({
            .name = "frames_wait",
            .description = "Wait until a number of frames is drawn, or until the picture has settled: all textures are as sharp as this camera needs them, the far versions of cells that are not loaded are there, the shaders of all materials are compiled, all light probes are ready, light_probes_fill is done and auto exposure has adapted. Models and pipelines need no waiting, they are finished when their call returns. Frames are drawn at full speed while it waits.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "frames": {"type": "integer", "minimum": 1, "maximum": 100000, "description": "Frames to draw at least, default 1"},
                    "until_ready": {"type": "boolean", "description": "Also wait for textures, far versions of cells, material shaders, light probes and auto exposure, default false"},
                    "timeout_seconds": {"type": "number", "minimum": 0.1, "maximum": 600, "description": "Default 60. When it runs out the answer has timed_out true and names what is unfinished"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                FrameWait::Desc desc;
                read(arguments, "frames", desc.frames);
                read(arguments, "timeout_seconds", desc.timeoutSeconds);
                desc.frames = std::clamp(desc.frames, 1u, 100000u);
                desc.timeoutSeconds = std::clamp(desc.timeoutSeconds, 0.1f, 600.0f);
                desc.untilReady = arguments.value("until_ready", desc.untilReady);

                auto wait = std::make_shared<FrameWait>(desc, editor, capture, sceneRenderer, window);
                return ToolResult::deferred([wait = std::move(wait)] { return wait->update(); });
            }
        });

        tools.add({
            .name = "performance_measure",
            .description = "Measure CPU and GPU times at up to 200 camera views. Returns [median, 95th percentile, maximum] in milliseconds of the frame and of every zone, plus draw calls and the slowest frames with the zones that took longer than usual as [zone, ms, median ms]. GPU times depend on the viewport size, so set it with viewport_set_size first; the result names it. Give a view an end to fly from one camera to the other during the samples, which shows stutter that a still camera hides. Vsync and the frame cap are off while it runs and frames are drawn at full speed, also in a hidden or unfocused editor. Other clients get a busy error. Camera and settings are put back at the end. Use a Release build, and nothing else heavy may run on the computer.",
            .inputSchema = std::string(R"({
                "type": "object",
                "properties": {
                    "views": {"type": "array", "minItems": 1, "maxItems": 200, "items": {"type": "object", "properties": {
                        "name": {"type": "string", "description": "Letters, digits, _ and -. Default view_000, view_001 and so on"},
                        "end": {"type": "object", "description": "Camera of the last sample. What it leaves out stays as at the start", "properties": {)") + k_cameraProperties + "}}," + k_cameraProperties + R"(
                    }}, "description": "What a view leaves out comes from the current camera. Default is one view, the current camera"},
                    "warmup_frames": {"type": "integer", "minimum": 0, "maximum": 5000, "description": "Frames drawn at each view before the samples, default 60"},
                    "sample_frames": {"type": "integer", "minimum": 2, "maximum": 5000, "description": "Frames measured at each view, default 200"},
                    "slowest_frames": {"type": "integer", "minimum": 0, "maximum": 20, "description": "Slowest frames to list for each view, default 3"},
                    "min_zone_ms": {"type": "number", "minimum": 0, "description": "Leaves out zones that never took this long, default 0.05"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                PerformanceRun::Desc desc;
                desc.views = readViews(arguments.value("views", nlohmann::json::array({nlohmann::json::object()})), camera.getCamera());
                read(arguments, "warmup_frames", desc.warmupFrames);
                read(arguments, "sample_frames", desc.sampleFrames);
                read(arguments, "slowest_frames", desc.slowestFrames);
                read(arguments, "min_zone_ms", desc.minZoneMs);
                desc.warmupFrames = std::min(desc.warmupFrames, 5000u);
                desc.sampleFrames = std::clamp(desc.sampleFrames, 2u, 5000u);
                desc.slowestFrames = std::min(desc.slowestFrames, 20u);

                auto run = std::make_shared<PerformanceRun>(std::move(desc), testMode.start({}), editor, camera, capture, renderGraph, profiler, window);
                return ToolResult::deferred([run = std::move(run)] { return run->update(); });
            }
        });
    }
} //namespace vlx::editor::tools
