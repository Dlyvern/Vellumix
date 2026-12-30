#ifndef VLX_EDITOR_TOOLS_REMOTE_CONTROL_HPP
#define VLX_EDITOR_TOOLS_REMOTE_CONTROL_HPP

#include <cstdint>
#include <memory>

namespace vlx::core
{
    class CpuProfiler;
    class ThreadPool;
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

namespace vlx::editor
{
    class Editor;
    class EditorCamera;
    class ViewportCapture;
    class WindowCapture;
}

namespace vlx::editor::tools
{
    class LogHistory;
    class RemoteServer;
    class TestMode;
    class ToolRegistry;

    class RemoteControl
    {
    public:
        static std::unique_ptr<RemoteControl> create(const gpu::Device& device, Editor& editor, EditorCamera& camera, ViewportCapture& capture, WindowCapture& windowCapture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window, const LogHistory& log, core::ThreadPool& threadPool, uint16_t port, bool hidden);
        ~RemoteControl();
        RemoteControl(const RemoteControl&) = delete;
        RemoteControl& operator=(const RemoteControl&) = delete;

        void poll();
        bool isBusy() const;
        bool isTimeFrozen() const;

    private:
        RemoteControl(Editor& editor, EditorCamera& camera);

        std::unique_ptr<TestMode> m_testMode;
        std::unique_ptr<ToolRegistry> m_tools;
        std::unique_ptr<RemoteServer> m_server;
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_REMOTE_CONTROL_HPP
