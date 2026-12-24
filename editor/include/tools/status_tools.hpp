#ifndef VLX_EDITOR_TOOLS_STATUS_TOOLS_HPP
#define VLX_EDITOR_TOOLS_STATUS_TOOLS_HPP

namespace vlx::core
{
    class CpuProfiler;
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
    class ToolRegistry;

    void addStatusTools(ToolRegistry& tools, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_STATUS_TOOLS_HPP
