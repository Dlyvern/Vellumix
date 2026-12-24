#ifndef VLX_EDITOR_TOOLS_REMOTE_CONTROL_HPP
#define VLX_EDITOR_TOOLS_REMOTE_CONTROL_HPP

#include <cstdint>
#include <memory>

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

namespace vlx::editor
{
    class Editor;
    class EditorCamera;
    class ViewportCapture;
}

namespace vlx::editor::tools
{
    class RemoteServer;
    class ToolRegistry;

    class RemoteControl
    {
    public:
        static std::unique_ptr<RemoteControl> create(Editor& editor, EditorCamera& camera, ViewportCapture& capture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window, uint16_t port);
        ~RemoteControl();
        RemoteControl(const RemoteControl&) = delete;
        RemoteControl& operator=(const RemoteControl&) = delete;

        void poll();
        bool isBusy() const;

    private:
        RemoteControl();

        std::unique_ptr<ToolRegistry> m_tools;
        std::unique_ptr<RemoteServer> m_server;
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_REMOTE_CONTROL_HPP
