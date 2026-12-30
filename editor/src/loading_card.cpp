#include "loading_card.hpp"

#include "vellumix/platform/splash_window.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/image.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/pixel_renderer.hpp"
#include "vellumix/ui/progress_bar.hpp"
#include "vellumix/ui/root.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <utility>

namespace vlx::editor
{
    LoadingCard::LoadingCard(Desc desc) : m_desc(std::move(desc)), m_progress{m_desc.step, std::nullopt}, m_thread([this](const std::stop_token& stop) { run(stop); })
    {

    }

    void LoadingCard::setProgress(std::string step, std::optional<float> fraction)
    {
        std::lock_guard lock(m_mutex);
        m_progress = {std::move(step), fraction};
    }

    LoadingCard::Progress LoadingCard::getProgress()
    {
        std::lock_guard lock(m_mutex);
        return m_progress;
    }

    void LoadingCard::run(const std::stop_token& stop)
    {
        constexpr const char* k_ellipsis = "\xE2\x80\xA6";
        constexpr uint32_t k_width = 480;
        constexpr uint32_t k_height = 180;
        constexpr float k_fontSize = 14.0f;
        constexpr float k_titleFontSize = 22.0f;
        constexpr float k_letterFontSize = 32.0f;
        constexpr float k_pictureSize = 60.0f;
        constexpr double k_waitSeconds = 0.03;

        const auto window = platform::SplashWindow::create({m_desc.title, k_width, k_height, m_desc.sameMonitorAs, m_desc.focusOnShow});

        if(!window)
            return;

        const math::Vec2 size(k_width, k_height);
        const float scale = window->getContentScale();

        ui::Root root;
        root.setSize(size);
        root.setLayout({.direction = ui::Direction::Column, .gap = 10.0f, .padding = {24.0f, 24.0f}});

        auto& header = root.add<ui::Widget>();
        header.setLayout({.direction = ui::Direction::Row, .gap = 16.0f, .align = ui::Align::Center});

        auto& picture = header.add<ui::Image>();
        picture.setSize(math::Vec2(k_pictureSize));
        picture.setPlaceholder(m_desc.title);

        const std::filesystem::path fontPath = ui::Font::getDefaultPath();
        const auto font = ui::Font::load(fontPath, k_fontSize, scale);
        const auto titleFont = ui::Font::load(fontPath, k_titleFontSize, scale, m_desc.title + k_ellipsis);
        const auto letterFont = ui::Font::load(fontPath, k_letterFontSize, scale, picture.getPlaceholderLetter());

        if(!font || !titleFont || !letterFont)
            return;

        root.setFont(*font);
        picture.setFont(*letterFont);

        auto& names = header.add<ui::Widget>();
        names.setLayout({.direction = ui::Direction::Column, .gap = 4.0f});
        names.setStretch(1.0f);

        auto& title = names.add<ui::Label>(m_desc.title);
        title.setFont(*titleFont);
        title.setElide(ui::Elide::End);

        names.add<ui::Label>(m_desc.subtitle).setStyle(ui::TextStyle::Dim);
        root.add<ui::Widget>().setStretch(1.0f);

        auto& status = root.add<ui::Widget>();
        status.setLayout({.direction = ui::Direction::Row, .gap = 16.0f});

        auto& step = status.add<ui::Label>("");
        step.setStyle(ui::TextStyle::Dim);
        step.setElide(ui::Elide::End);
        step.setStretch(1.0f);

        auto& percent = status.add<ui::Label>("");
        auto& bar = root.add<ui::ProgressBar>();

        ui::Canvas canvas;
        ui::PixelRenderer renderer;

        while(!stop.stop_requested())
        {
            const Progress progress = getProgress();
            const int percentage = static_cast<int>(std::clamp(progress.fraction.value_or(0.0f), 0.0f, 1.0f) * 100.0f);

            step.setText(progress.step);
            percent.setText(progress.fraction ? std::format("{}%", percentage) : "");
            bar.setValue(static_cast<float>(percentage) / 100.0f);

            if(root.needsRedraw())
            {
                root.draw(canvas);
                window->show(renderer.render(canvas.getDrawData(), size, window->getPixelWidth(), window->getPixelHeight(), root.getTheme().popup));
            }

            window->waitEvents(k_waitSeconds);
        }
    }
} //namespace vlx::editor
