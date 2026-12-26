#ifndef VLX_EDITOR_TOOLS_FRAME_TOOLS_HPP
#define VLX_EDITOR_TOOLS_FRAME_TOOLS_HPP

namespace vlx::core
{
    class CpuProfiler;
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

    void addFrameTools(ToolRegistry& tools, TestMode& testMode, const Editor& editor, EditorCamera& camera, const ViewportCapture& capture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_FRAME_TOOLS_HPP
