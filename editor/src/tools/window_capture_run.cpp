#include "tools/window_capture_run.hpp"

#include "tools/json_convert.hpp"

#include "editor.hpp"
#include "window_capture.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/thread_pool.hpp"
#include "vellumix/platform/window.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <stdexcept>
#include <utility>
#include <vector>

namespace vlx::editor::tools
{
    namespace
    {
        constexpr uint32_t k_settleFrames = 3;
        constexpr std::chrono::seconds k_longestPictureWait{10};
    } //namespace

    WindowCaptureRun::WindowCaptureRun(Desc desc, Editor& editor, WindowCapture& capture, const platform::Window& window, core::ThreadPool& threadPool) : m_desc(std::move(desc)), m_editor(editor), m_capture(capture), m_window(window), m_threadPool(threadPool)
    {
        findPanelArea();
        m_editor.sharpenTextures();
    }

    std::optional<ToolResult> WindowCaptureRun::update()
    {
        if(m_result.valid())
        {
            if(m_result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return std::nullopt;

            return m_result.get();
        }

        if(!m_requested || m_requested->status == ViewportCapture::Status::Pending)
        {
            if(m_window.isMinimized())
                return ToolResult::error("The editor is minimized, so nothing is drawn");

            if(!m_requested && isSettled())
            {
                m_area = findPanelArea();
                m_requested = m_capture.request();
            }

            return std::nullopt;
        }

        if(m_requested->status == ViewportCapture::Status::Failed)
            return ToolResult::error("Failed to take a picture of the window, see log_read");

        m_result = m_threadPool.submit([picture = m_requested, area = m_area, desc = m_desc] { return makeResult(picture->image, area, desc); });
        return std::nullopt;
    }

    bool WindowCaptureRun::isSettled()
    {
        if(m_editor.isSharpeningTextures() || ++m_frames <= k_settleFrames)
            return false;

        return !m_editor.getUi().isLoadingPictures() || Clock::now() - m_start > k_longestPictureWait;
    }

    std::optional<ImageArea> WindowCaptureRun::findPanelArea() const
    {
        if(m_desc.panel.empty())
            return std::nullopt;

        const std::vector<ui::DockPanel*>& panels = m_editor.getUi().getPanels();
        const auto found = std::ranges::find(panels, m_desc.panel, [](const ui::DockPanel* panel) { return panel->getName(); });

        if(found == panels.end())
        {
            std::string names;

            for(const ui::DockPanel* panel : panels)
                names += std::format("{}\"{}\"", names.empty() ? "" : ", ", panel->getName());

            throw std::invalid_argument(std::format("There is no panel \"{}\", there are {}", m_desc.panel, names));
        }

        if(!(*found)->isVisible())
            throw std::invalid_argument(std::format("The panel \"{}\" is closed or behind another tab, so it is not in the picture. In a hidden editor command_run with its name shows it", m_desc.panel));

        return m_editor.getUi().getPixelArea(**found);
    }

    ToolResult WindowCaptureRun::makeResult(const Image& window, const std::optional<ImageArea>& area, const Desc& desc)
    {
        const Image picture = area ? cutOut(window, *area) : window;

        if(!desc.file.empty())
        {
            if(!writePng(desc.file, picture))
                return ToolResult::error(std::format("Failed to write the picture to {}", core::toUtf8(desc.file)));

            return toResult({{"file", core::toUtf8(desc.file)}, {"width", picture.width}, {"height", picture.height}});
        }

        const std::vector<uint8_t> png = encodePng(shrinkToWidth(picture, desc.maxWidth));

        if(png.empty())
            return ToolResult::error("Failed to encode the picture");

        return ToolResult::png(png);
    }
} //namespace vlx::editor::tools
