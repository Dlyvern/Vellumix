#include "tools/remote_control.hpp"

#include "tools/camera_tools.hpp"
#include "tools/capture_tools.hpp"
#include "tools/frame_tools.hpp"
#include "tools/log_tools.hpp"
#include "tools/remote_server.hpp"
#include "tools/scene_tools.hpp"
#include "tools/settings_tools.hpp"
#include "tools/status_tools.hpp"
#include "tools/test_mode.hpp"
#include "tools/tool_registry.hpp"
#include "tools/window_tools.hpp"
#include "tools/world_tools.hpp"

namespace vlx::editor::tools
{
    std::unique_ptr<RemoteControl> RemoteControl::create(const gpu::Device& device, Editor& editor, EditorCamera& camera, ViewportCapture& capture, WindowCapture& windowCapture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window, const LogHistory& log, core::ThreadPool& threadPool, uint16_t port, bool hidden)
    {
        auto control = std::unique_ptr<RemoteControl>(new RemoteControl(editor, camera));

        addStatusTools(*control->m_tools, device, editor, renderGraph, sceneRenderer, profiler, window);
        addLogTools(*control->m_tools, log);
        addCameraTools(*control->m_tools, camera);
        addSceneTools(*control->m_tools, editor, window);
        addWorldTools(*control->m_tools, editor);
        addSettingsTools(*control->m_tools, editor);
        addCaptureTools(*control->m_tools, *control->m_testMode, editor, camera, capture, renderGraph, sceneRenderer, window, threadPool);
        addFrameTools(*control->m_tools, *control->m_testMode, editor, camera, capture, renderGraph, sceneRenderer, profiler, window);
        addWindowTools(*control->m_tools, editor, windowCapture, window, threadPool, hidden);

        control->m_server = RemoteServer::create(*control->m_tools, *control->m_testMode, port);

        if(!control->m_server)
            return nullptr;

        return control;
    }

    RemoteControl::RemoteControl(Editor& editor, EditorCamera& camera) : m_testMode(std::make_unique<TestMode>(editor, camera)), m_tools(std::make_unique<ToolRegistry>())
    {

    }

    RemoteControl::~RemoteControl() = default;

    void RemoteControl::poll()
    {
        m_server->poll();
    }

    bool RemoteControl::isBusy() const
    {
        return m_server->isBusy();
    }

    bool RemoteControl::isTimeFrozen() const
    {
        return m_testMode->isTimeFrozen();
    }
} //namespace vlx::editor::tools
