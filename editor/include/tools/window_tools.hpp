#ifndef VLX_EDITOR_TOOLS_WINDOW_TOOLS_HPP
#define VLX_EDITOR_TOOLS_WINDOW_TOOLS_HPP

namespace vlx::core
{
    class ThreadPool;
}

namespace vlx::editor
{
    class Editor;
    class WindowCapture;
}

namespace vlx::platform
{
    class Window;
}

namespace vlx::editor::tools
{
    class ToolRegistry;

    void addWindowTools(ToolRegistry& tools, Editor& editor, WindowCapture& capture, const platform::Window& window, core::ThreadPool& threadPool, bool hidden);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_WINDOW_TOOLS_HPP
