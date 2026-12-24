#include "tools/capture_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "viewport_capture.hpp"

#include "vellumix/platform/window.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <optional>
#include <vector>

namespace vlx::editor::tools
{
    namespace
    {
        constexpr uint32_t k_defaultMaxWidth = 1280;
        constexpr uint32_t k_minWidth = 64;
    } //namespace

    void addCaptureTools(ToolRegistry& tools, ViewportCapture& capture, const platform::Window& window)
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
    }
} //namespace vlx::editor::tools
