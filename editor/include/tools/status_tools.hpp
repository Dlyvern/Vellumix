#ifndef VLX_EDITOR_TOOLS_STATUS_TOOLS_HPP
#define VLX_EDITOR_TOOLS_STATUS_TOOLS_HPP

namespace vlx::core
{
    class CpuProfiler;
}

namespace vlx::editor
{
    class Editor;
}

namespace vlx::engine
{
    class SceneRenderer;
}

namespace vlx::gpu
{
    class Device;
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
    class ToolRegistry;

    void addStatusTools(ToolRegistry& tools, const gpu::Device& device, const Editor& editor, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_STATUS_TOOLS_HPP
