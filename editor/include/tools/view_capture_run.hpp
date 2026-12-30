#ifndef VLX_EDITOR_TOOLS_VIEW_CAPTURE_RUN_HPP
#define VLX_EDITOR_TOOLS_VIEW_CAPTURE_RUN_HPP

#include "camera_view.hpp"
#include "test_mode.hpp"
#include "tool_result.hpp"

#include "viewport_capture.hpp"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::core
{
    class ThreadPool;
}

namespace vlx::editor
{
    class Editor;
    class EditorCamera;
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
    class ViewCaptureRun
    {
    public:
        struct Desc
        {
            std::vector<CameraView> views;
            std::filesystem::path folder;
            uint32_t settleFrames{0};
        };

        ViewCaptureRun(Desc desc, std::unique_ptr<TestMode::Session> session, Editor& editor, EditorCamera& camera, ViewportCapture& capture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const platform::Window& window, core::ThreadPool& threadPool);

        std::optional<ToolResult> update();

    private:
        struct Writing
        {
            size_t view{0};
            std::future<bool> written;
        };

        void beginView();
        void requestWhenSettled();
        void saveView();
        std::optional<size_t> findFailedWrite();

        Desc m_desc;
        std::unique_ptr<TestMode::Session> m_session;
        Editor& m_editor;
        EditorCamera& m_camera;
        ViewportCapture& m_capture;
        const graph::RenderGraph& m_renderGraph;
        const engine::SceneRenderer& m_sceneRenderer;
        const platform::Window& m_window;
        core::ThreadPool& m_threadPool;

        std::deque<Writing> m_writing;
        bool m_viewStarted{false};
        bool m_waitsForTextures{false};
        size_t m_view{0};
        uint64_t m_firstFrame{0};
        std::shared_ptr<const ViewportCapture::Capture> m_requested;
        uint32_t m_drawCalls{0};
        nlohmann::json m_saved = nlohmann::json::array();
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_VIEW_CAPTURE_RUN_HPP
