#ifndef VLX_EDITOR_TOOLS_FRAME_WAIT_HPP
#define VLX_EDITOR_TOOLS_FRAME_WAIT_HPP

#include "tool_result.hpp"

#include <nlohmann/json_fwd.hpp>

#include <chrono>
#include <cstdint>
#include <optional>

namespace vlx::editor
{
    class Editor;
    class ViewportCapture;
}

namespace vlx::engine
{
    class SceneRenderer;
}

namespace vlx::platform
{
    class Window;
}

namespace vlx::editor::tools
{
    class FrameWait
    {
    public:
        struct Desc
        {
            uint32_t frames{1};
            bool untilReady{false};
            float timeoutSeconds{60.0f};
        };

        FrameWait(const Desc& desc, const Editor& editor, const ViewportCapture& capture, const engine::SceneRenderer& sceneRenderer, const platform::Window& window);

        std::optional<ToolResult> update();

    private:
        using Clock = std::chrono::steady_clock;

        void watchExposure(Clock::time_point now);
        nlohmann::json findUnfinished() const;

        Desc m_desc;
        const Editor& m_editor;
        const ViewportCapture& m_capture;
        const engine::SceneRenderer& m_sceneRenderer;
        const platform::Window& m_window;

        Clock::time_point m_start;
        uint64_t m_firstFrame{0};

        Clock::time_point m_exposureTime;
        float m_exposure{0.0f};
        bool m_exposureSteady{false};
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_FRAME_WAIT_HPP
