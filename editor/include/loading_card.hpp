#ifndef VLX_EDITOR_LOADING_CARD_HPP
#define VLX_EDITOR_LOADING_CARD_HPP

#include "vellumix/platform/window.hpp"

#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

namespace vlx::editor
{
    class LoadingCard
    {
    public:
        struct Desc
        {
            std::string title;
            std::string subtitle;
            std::string step;
            platform::NativeWindowHandle sameMonitorAs;
            bool focusOnShow{true};
        };

        explicit LoadingCard(Desc desc);
        LoadingCard(const LoadingCard&) = delete;
        LoadingCard& operator=(const LoadingCard&) = delete;

        void setProgress(std::string step, std::optional<float> fraction = std::nullopt);

    private:
        struct Progress
        {
            std::string step;
            std::optional<float> fraction;
        };

        void run(const std::stop_token& stop);
        Progress getProgress();

        const Desc m_desc;
        std::mutex m_mutex;
        Progress m_progress;
        std::jthread m_thread;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_LOADING_CARD_HPP
