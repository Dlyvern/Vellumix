#ifndef VLX_EDITOR_TOOLS_WINDOW_CAPTURE_RUN_HPP
#define VLX_EDITOR_TOOLS_WINDOW_CAPTURE_RUN_HPP

#include "tool_result.hpp"

#include "image.hpp"
#include "viewport_capture.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>

namespace vlx::core
{
    class ThreadPool;
}

namespace vlx::platform
{
    class Window;
}

namespace vlx::editor
{
    class Editor;
    class WindowCapture;
}

namespace vlx::editor::tools
{
    class WindowCaptureRun
    {
    public:
        struct Desc
        {
            std::string panel;
            std::filesystem::path file;
            uint32_t maxWidth{0};
        };

        WindowCaptureRun(Desc desc, Editor& editor, WindowCapture& capture, const platform::Window& window, core::ThreadPool& threadPool);

        std::optional<ToolResult> update();

    private:
        using Clock = std::chrono::steady_clock;

        bool isSettled();
        std::optional<ImageArea> findPanelArea() const;
        static ToolResult makeResult(const Image& window, const std::optional<ImageArea>& area, const Desc& desc);

        Desc m_desc;
        Editor& m_editor;
        WindowCapture& m_capture;
        const platform::Window& m_window;
        core::ThreadPool& m_threadPool;

        Clock::time_point m_start{Clock::now()};
        uint32_t m_frames{0};
        std::optional<ImageArea> m_area;
        std::shared_ptr<const ViewportCapture::Capture> m_requested;
        std::future<ToolResult> m_result;
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_WINDOW_CAPTURE_RUN_HPP
