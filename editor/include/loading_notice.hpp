#ifndef VLX_EDITOR_LOADING_NOTICE_HPP
#define VLX_EDITOR_LOADING_NOTICE_HPP

#include "engine/load_progress.hpp"

#include "vellumix/ui/label.hpp"
#include "vellumix/ui/panel.hpp"
#include "vellumix/ui/progress_bar.hpp"
#include "vellumix/ui/widget.hpp"

#include <chrono>
#include <filesystem>
#include <optional>
#include <vector>

namespace vlx::editor
{
    class LoadingNotice : public ui::Panel
    {
    public:
        LoadingNotice();

        void update(const std::optional<engine::LoadProgress>& progress);
        void addFailure(const std::filesystem::path& model);

        bool showsProgress() const;

    private:
        using Clock = std::chrono::steady_clock;

        void addProgress();
        void addFailures();
        void showProgress(const engine::LoadProgress& progress);
        void closeFailures();

        ui::Widget* m_progress{nullptr};
        ui::Label* m_step{nullptr};
        ui::Label* m_percent{nullptr};
        ui::ProgressBar* m_bar{nullptr};

        ui::Widget* m_failures{nullptr};
        ui::Label* m_failureText{nullptr};
        std::vector<std::filesystem::path> m_failed;

        std::optional<Clock::time_point> m_loadingSince;
        std::optional<Clock::time_point> m_shownSince;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_LOADING_NOTICE_HPP
