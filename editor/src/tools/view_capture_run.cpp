#include "tools/view_capture_run.hpp"

#include "tools/json_convert.hpp"

#include "editor.hpp"
#include "editor_camera.hpp"
#include "image.hpp"

#include "engine/scene_renderer.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/thread_pool.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/platform/window.hpp"

#include <chrono>
#include <format>
#include <string>
#include <utility>

namespace vlx::editor::tools
{
    ViewCaptureRun::ViewCaptureRun(Desc desc, std::unique_ptr<TestMode::Session> session, Editor& editor, EditorCamera& camera, ViewportCapture& capture, const graph::RenderGraph& renderGraph, const engine::SceneRenderer& sceneRenderer, const platform::Window& window, core::ThreadPool& threadPool) :
    m_desc(std::move(desc)), m_session(std::move(session)), m_editor(editor), m_camera(camera), m_capture(capture), m_renderGraph(renderGraph), m_sceneRenderer(sceneRenderer), m_window(window), m_threadPool(threadPool)
    {

    }

    std::optional<ToolResult> ViewCaptureRun::update()
    {
        if(const std::optional<size_t> failed = findFailedWrite())
            return ToolResult::error(std::format("Failed to write the picture of \"{}\" to {}", m_desc.views[*failed].name, core::toUtf8(m_desc.folder)));

        if(m_view == m_desc.views.size())
        {
            if(!m_writing.empty())
                return std::nullopt;

            return toResult(
            {
                {"folder", core::toUtf8(m_desc.folder)},
                {"width", m_requested->image.width},
                {"height", m_requested->image.height},
                {"objects", m_sceneRenderer.getStats().objects},
                {"views", m_saved}
            });
        }

        if(m_window.isMinimized())
            return ToolResult::error("The editor is minimized, so nothing is rendered");

        if(!m_viewStarted)
        {
            const size_t mostWriting = size_t(m_threadPool.getThreadCount()) * 2;

            if(m_writing.size() < mostWriting)
                beginView();

            return std::nullopt;
        }

        m_camera.getCamera() = m_desc.views[m_view].camera;

        if(!m_requested)
        {
            requestWhenSettled();
            return std::nullopt;
        }

        if(m_requested->frame != 0 && m_requested->frame == m_capture.getDrawnFrames())
            m_drawCalls = m_renderGraph.getLastFrameStats().drawCalls;

        if(m_requested->status == ViewportCapture::Status::Pending)
            return std::nullopt;

        if(m_requested->status == ViewportCapture::Status::Failed)
            return ToolResult::error("Failed to capture the viewport, see the editor log");

        if(m_requested->frame != m_firstFrame + m_desc.settleFrames + 1)
            return ToolResult::error("Another capture was running at the same time, try again");

        saveView();
        m_viewStarted = false;
        ++m_view;
        return update();
    }

    void ViewCaptureRun::beginView()
    {
        m_viewStarted = true;
        m_requested.reset();
        m_firstFrame = m_capture.getDrawnFrames();
        m_camera.getCamera() = m_desc.views[m_view].camera;

        m_waitsForTextures = m_desc.settleFrames > 0;

        if(m_waitsForTextures)
            m_editor.sharpenTextures();

        requestWhenSettled();
    }

    void ViewCaptureRun::requestWhenSettled()
    {
        if(m_editor.isSharpeningTextures())
            return;

        if(std::exchange(m_waitsForTextures, false))
            m_firstFrame = m_capture.getDrawnFrames();

        if(m_capture.getDrawnFrames() >= m_firstFrame + m_desc.settleFrames)
            m_requested = m_capture.request();
    }

    void ViewCaptureRun::saveView()
    {
        const std::string file = m_desc.views[m_view].name + ".png";

        m_saved.push_back({{"file", file}, {"draw_calls", m_drawCalls}, {"visible_objects", m_sceneRenderer.getStats().visibleObjects}});

        m_writing.push_back({m_view, m_threadPool.submit([path = m_desc.folder / file, capture = m_requested]
        {
            return writePng(path, capture->image);
        })});
    }

    std::optional<size_t> ViewCaptureRun::findFailedWrite()
    {
        while(!m_writing.empty() && m_writing.front().written.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            Writing finished = std::move(m_writing.front());
            m_writing.pop_front();

            if(!finished.written.get())
                return finished.view;
        }

        return std::nullopt;
    }
} //namespace vlx::editor::tools
