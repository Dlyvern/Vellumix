#include "tools/capture_tools.hpp"

#include "tools/camera_view.hpp"
#include "tools/folder_comparison.hpp"
#include "tools/json_convert.hpp"
#include "tools/test_mode.hpp"
#include "tools/tool_registry.hpp"
#include "tools/view_capture_run.hpp"

#include "editor.hpp"
#include "editor_camera.hpp"
#include "viewport_capture.hpp"

#include "vellumix/platform/window.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vlx::editor::tools
{
    namespace
    {
        constexpr uint32_t k_defaultMaxWidth = 1280;
        constexpr uint32_t k_minWidth = 64;
        constexpr uint32_t k_minViewportSide = 64;
        constexpr uint32_t k_maxViewportSide = 8192;
        constexpr uint32_t k_defaultSettleFrames = 6;
        constexpr uint32_t k_maxSettleFrames = 10000;
    } //namespace

    void addCaptureTools(ToolRegistry& tools, TestMode& testMode, Editor& editor, EditorCamera& camera, ViewportCapture& capture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const platform::Window& window, core::ThreadPool& threadPool)
    {
        tools.add({
            .name = "viewport_capture",
            .description = "Screenshot of the 3D viewport as PNG, including the selection outline but no panels or gizmo. Works while the editor is in the background, but not while it is minimized.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "max_width": {"type": "integer", "minimum": 64, "description": "Larger viewports are scaled down to this width, default 1280"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                uint32_t maxWidth = k_defaultMaxWidth;
                read(arguments, "max_width", maxWidth);
                maxWidth = std::max(maxWidth, k_minWidth);

                return ToolResult::deferred([&window, maxWidth, requested = capture.request()]() -> std::optional<ToolResult>
                {
                    if(requested->status == ViewportCapture::Status::Pending)
                    {
                        if(window.isMinimized())
                            return ToolResult::error("The editor is minimized, so nothing is rendered");

                        return std::nullopt;
                    }

                    if(requested->status == ViewportCapture::Status::Failed)
                        return ToolResult::error("Failed to capture the viewport, see the editor log");

                    const std::vector<uint8_t> png = encodePng(shrinkToWidth(requested->image, maxWidth));

                    if(png.empty())
                        return ToolResult::error("Failed to encode the screenshot");

                    return ToolResult::png(png);
                });
            }
        });

        tools.add({
            .name = "viewport_set_size",
            .description = "Render the 3D viewport with a fixed size in pixels, no matter how large the window and its panels are. Use it before captures and measurements, so that they can be repeated: without it the size depends on the window and the panel layout. It counts from the next frame on and stays until it is changed or the editor closes. A visible panel shows the picture scaled to fit. Leave both sizes out to follow the panel again, always do that at the end in an editor the user opened.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "width": {"type": "integer", "minimum": 64, "maximum": 8192, "description": "For example 1920. Give height too"},
                    "height": {"type": "integer", "minimum": 64, "maximum": 8192, "description": "For example 1080. Give width too"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                gpu::Extent2D size;
                const bool hasWidth = read(arguments, "width", size.width);
                const bool hasHeight = read(arguments, "height", size.height);

                if(hasWidth != hasHeight)
                    return ToolResult::error("Give both width and height, or neither to follow the panel again");

                if(!hasWidth)
                {
                    editor.setFixedViewportSize(std::nullopt);
                    return toResult({{"fixed", false}});
                }

                if(std::min(size.width, size.height) < k_minViewportSide || std::max(size.width, size.height) > k_maxViewportSide)
                    return ToolResult::error(std::format("width and height must be between {} and {}", k_minViewportSide, k_maxViewportSide));

                editor.setFixedViewportSize(size);
                return toResult({{"fixed", true}, {"width", size.width}, {"height", size.height}});
            }
        });

        tools.add({
            .name = "viewport_capture_views",
            .description = "Save lossless pictures of up to 200 camera views as <name>.png into a folder, for comparing two versions with viewport_compare. They are as large as the viewport, see viewport_set_size. Returns draw calls and visible objects of each captured frame, no picture data. While it runs, time stands still for clouds, wind and scripts, auto exposure, vsync and the frame cap are off, and other clients get a busy error. Camera and settings are put back at the end. Clouds still start at another place after every editor start and light probes depend on the frames before, so turn both off for an exact comparison.",
            .inputSchema = std::string(R"({
                "type": "object",
                "properties": {
                    "folder": {"type": "string", "description": "Absolute path, outside the project. Created if missing, pictures with the same names are replaced"},
                    "views": {"type": "array", "minItems": 1, "maxItems": 200, "items": {"type": "object", "properties": {
                        "name": {"type": "string", "description": "File name without .png, letters, digits, _ and -. Default view_000, view_001 and so on"},)") + k_cameraProperties + R"(
                    }}, "description": "What a view leaves out comes from the current camera"},
                    "settle_frames": {"type": "integer", "minimum": 0, "maximum": 10000, "description": "Frames drawn with the new camera before the captured one, default 6. 0 captures the very first frame after the jump, which shows data that is a frame old"},
                    "exposure": {"type": "number", "minimum": -6, "maximum": 18, "description": "Fixed EV100 for all views. Required while auto exposure is on, because the pictures could not be repeated otherwise. Sunny day about 15"}
                },
                "required": ["folder", "views"]
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                ViewCaptureRun::Desc desc;
                desc.views = readViews(arguments.at("views"), camera.getCamera());
                desc.folder = readPath(arguments, "folder");
                desc.settleFrames = k_defaultSettleFrames;

                if(read(arguments, "settle_frames", desc.settleFrames) && desc.settleFrames > k_maxSettleFrames)
                    return ToolResult::error(std::format("settle_frames must be at most {}", k_maxSettleFrames));

                if(std::any_of(desc.views.begin(), desc.views.end(), [](const CameraView& view) { return view.end.has_value(); }))
                    return ToolResult::error("Only performance_measure can move the camera, a captured view has no end");

                float exposure = editor.getSettings().exposure;

                if(!read(arguments, "exposure", exposure) && editor.getSettings().autoExposure.enabled)
                    return ToolResult::error("Auto exposure is on, so pass a fixed exposure. Sunny day about 15, dusk about 8, a room with lamps 2 to 4");

                std::filesystem::create_directories(desc.folder);

                TestMode::Options options;
                options.freezeTime = true;
                options.exposure = std::clamp(exposure, -6.0f, 18.0f);

                auto run = std::make_shared<ViewCaptureRun>(std::move(desc), testMode.start(options), camera, capture, renderGraph, sceneRenderer, window, threadPool);
                return ToolResult::deferred([run = std::move(run)] { return run->update(); });
            }
        });

        tools.add({
            .name = "viewport_compare",
            .description = "Compare the PNG files of two folders that have the same name, usually from viewport_capture_views of two editor builds. Works on the files only. Returns how many are identical, and for each different one the number of different pixels and the largest difference of a colour channel (1 to 255). Missing files and different sizes are listed as problems.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "folder_a": {"type": "string", "description": "Absolute path"},
                    "folder_b": {"type": "string", "description": "Absolute path"}
                },
                "required": ["folder_a", "folder_b"]
            })",
            .run = [&threadPool](const nlohmann::json& arguments)
            {
                auto comparison = std::make_shared<FolderComparison>(readPath(arguments, "folder_a"), readPath(arguments, "folder_b"), threadPool);
                return ToolResult::deferred([comparison = std::move(comparison)] { return comparison->update(); });
            }
        });
    }
} //namespace vlx::editor::tools
