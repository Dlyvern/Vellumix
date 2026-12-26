#ifndef VLX_EDITOR_TOOLS_CAPTURE_TOOLS_HPP
#define VLX_EDITOR_TOOLS_CAPTURE_TOOLS_HPP

namespace vlx::core
{
    class ThreadPool;
}

namespace vlx::editor
{
    class Editor;
    class EditorCamera;
    class ViewportCapture;
}

namespace vlx::engine
{
    class SceneRenderer;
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
    class TestMode;
    class ToolRegistry;

    void addCaptureTools(ToolRegistry& tools, TestMode& testMode, Editor& editor, EditorCamera& camera, ViewportCapture& capture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const platform::Window& window, core::ThreadPool& threadPool);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_CAPTURE_TOOLS_HPP
