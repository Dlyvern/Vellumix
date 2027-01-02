#include "tools/frame_wait.hpp"

#include "tools/json_convert.hpp"

#include "editor.hpp"
#include "viewport_capture.hpp"

#include "engine/scene_renderer.hpp"
#include "vellumix/platform/window.hpp"

#include <nlohmann/json.hpp>

#include <cmath>

namespace vlx::editor::tools
{
    FrameWait::FrameWait(const Desc& desc, Editor& editor, const ViewportCapture& capture, const engine::SceneRenderer& sceneRenderer, const platform::Window& window) :
    m_desc(desc), m_editor(editor), m_capture(capture), m_sceneRenderer(sceneRenderer), m_window(window), m_start(Clock::now()), m_firstFrame(capture.getDrawnFrames()), m_exposureTime(m_start), m_exposure(editor.getSettings().exposure)
    {
        if(desc.untilReady)
            editor.sharpenTextures();
    }

    std::optional<ToolResult> FrameWait::update()
    {
        if(m_window.isMinimized())
            return ToolResult::error("The editor is minimized, so nothing is rendered");

        const Clock::time_point now = Clock::now();
        const float seconds = std::chrono::duration<float>(now - m_start).count();
        const uint64_t frames = m_capture.getDrawnFrames() - m_firstFrame;

        watchExposure(now);

        const bool enoughFrames = frames >= m_desc.frames;
        const bool timedOut = seconds >= m_desc.timeoutSeconds;

        if(!enoughFrames && !timedOut)
            return std::nullopt;

        nlohmann::json result = {{"frames", frames}, {"seconds", toNumber(seconds)}, {"timed_out", !enoughFrames}};

        if(m_desc.untilReady)
        {
            const nlohmann::json unfinished = findUnfinished();

            if(!unfinished.empty() && !timedOut)
                return std::nullopt;

            result["ready"] = unfinished.empty();
            result["timed_out"] = !enoughFrames || !unfinished.empty();

            if(!unfinished.empty())
                result["unfinished"] = unfinished;
        }

        return toResult(result);
    }

    void FrameWait::watchExposure(Clock::time_point now)
    {
        constexpr std::chrono::milliseconds k_interval{250};
        constexpr float k_steadyChange = 0.01f;

        if(now - m_exposureTime < k_interval)
            return;

        const float exposure = m_editor.getSettings().exposure;
        m_exposureSteady = std::abs(exposure - m_exposure) < k_steadyChange;
        m_exposure = exposure;
        m_exposureTime = now;
    }

    nlohmann::json FrameWait::findUnfinished() const
    {
        nlohmann::json unfinished = nlohmann::json::object();

        const engine::SceneRenderer::Stats& stats = m_sceneRenderer.getStats();

        if(stats.readyProbes < stats.probes)
            unfinished["probes"] = {{"ready", stats.readyProbes}, {"all", stats.probes}};

        if(m_sceneRenderer.getProbeFillStatus().isFilling())
            unfinished["probe_fill"] = toJson(m_sceneRenderer.getProbeFillStatus());

        if(m_editor.isLoadingCells())
            unfinished["cells"] = "still loading";

        if(m_editor.isLoadingFarVersions())
            unfinished["far_versions"] = "still being made or loading";

        if(m_editor.isLoadingModels())
            unfinished["models"] = "still loading";

        if(m_editor.isSharpeningTextures())
            unfinished["textures"] = "still loading";

        if(m_editor.isCompilingShaders() || !m_editor.arePipelinesReady())
            unfinished["shaders"] = "still compiling";

        const EditorSettings& settings = m_editor.getSettings();

        const bool measures = settings.debugView == engine::DebugView::Lit || settings.debugView == engine::DebugView::LocalExposure;

        if(settings.autoExposure.enabled && measures && !m_exposureSteady)
            unfinished["auto_exposure"] = "still adapting";

        return unfinished;
    }
} //namespace vlx::editor::tools
