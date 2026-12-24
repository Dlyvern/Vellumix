#ifndef VLX_EDITOR_TOOLS_CAPTURE_TOOLS_HPP
#define VLX_EDITOR_TOOLS_CAPTURE_TOOLS_HPP

namespace vlx::editor
{
    class ViewportCapture;
}

namespace vlx::platform
{
    class Window;
}

namespace vlx::editor::tools
{
    class ToolRegistry;

    void addCaptureTools(ToolRegistry& tools, ViewportCapture& capture, const platform::Window& window);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_CAPTURE_TOOLS_HPP
