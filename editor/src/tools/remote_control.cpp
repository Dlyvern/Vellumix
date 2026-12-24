#include "tools/remote_control.hpp"

#include "tools/camera_tools.hpp"
#include "tools/capture_tools.hpp"
#include "tools/remote_server.hpp"
#include "tools/scene_tools.hpp"
#include "tools/settings_tools.hpp"
#include "tools/status_tools.hpp"
#include "tools/tool_registry.hpp"

namespace vlx::editor::tools
{
    std::unique_ptr<RemoteControl> RemoteControl::create(Editor& editor, EditorCamera& camera, ViewportCapture& capture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const core::CpuProfiler& profiler, const platform::Window& window, uint16_t port)
    {
        auto control = std::unique_ptr<RemoteControl>(new RemoteControl());

        addStatusTools(*control->m_tools, renderGraph, sceneRenderer, profiler, window);
        addCameraTools(*control->m_tools, camera);
        addSceneTools(*control->m_tools, editor);
        addSettingsTools(*control->m_tools, editor);
        addCaptureTools(*control->m_tools, capture, window);

        control->m_server = RemoteServer::create(*control->m_tools, port);

        if(!control->m_server)
            return nullptr;

        return control;
    }

    RemoteControl::RemoteControl() : m_tools(std::make_unique<ToolRegistry>())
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
} //namespace vlx::editor::tools
