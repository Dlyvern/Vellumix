#include "loading_notice.hpp"

#include "icons.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/button.hpp"

#include <algorithm>
#include <format>
#include <string>

namespace vlx::editor
{
    LoadingNotice::LoadingNotice()
    {
        constexpr float k_width = 320.0f;
        constexpr float k_gap = 12.0f;
        constexpr math::Vec2 k_padding(12.0f, 10.0f);

        setLayout({ui::Direction::Column, k_gap, k_padding});
        setSize({k_width, 0.0f});
        setVisible(false);

        addProgress();
        addFailures();
    }

    void LoadingNotice::addProgress()
    {
        constexpr float k_gap = 8.0f;
        constexpr float k_barHeight = 4.0f;

        m_progress = &add<ui::Widget>();
        m_progress->setLayout({ui::Direction::Column, k_gap});
        m_progress->setVisible(false);

        auto& row = m_progress->add<ui::Widget>();
        row.setLayout({ui::Direction::Row, k_gap});

        m_step = &row.add<ui::Label>("");
        m_step->setElide(ui::Elide::End);
        m_step->setStretch(1.0f);

        m_percent = &row.add<ui::Label>("");
        m_percent->setStyle(ui::TextStyle::Dim);

        m_bar = &m_progress->add<ui::ProgressBar>();
        m_bar->setSize({0.0f, k_barHeight});
    }

    void LoadingNotice::addFailures()
    {
        constexpr float k_gap = 8.0f;

        m_failures = &add<ui::Widget>();
        m_failures->setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});
        m_failures->setVisible(false);

        auto& texts = m_failures->add<ui::Widget>();
        texts.setLayout({ui::Direction::Column, 2.0f});
        texts.setStretch(1.0f);

        m_failureText = &texts.add<ui::Label>("");
        m_failureText->setStyle(ui::TextStyle::Warning);
        m_failureText->setElide(ui::Elide::End);

        auto& hint = texts.add<ui::Label>("The log says why.");
        hint.setStyle(ui::TextStyle::Dim);

        auto& close = m_failures->add<ui::Button>("");
        close.setIcon(icons::drawCross);
        close.setTooltip("Close");
        close.onClicked = [this] { closeFailures(); };
    }

    void LoadingNotice::update(const std::optional<engine::LoadProgress>& progress)
    {
        constexpr std::chrono::milliseconds k_delay{200};
        constexpr std::chrono::milliseconds k_minTime{500};

        const Clock::time_point now = Clock::now();

        if(progress)
        {
            if(!m_loadingSince)
                m_loadingSince = now;

            if(!m_shownSince && now - *m_loadingSince >= k_delay)
                m_shownSince = now;

            if(m_shownSince)
                showProgress(*progress);
        }
        else
        {
            m_loadingSince.reset();

            if(m_shownSince && now - *m_shownSince >= k_minTime)
                m_shownSince.reset();
        }

        m_progress->setVisible(m_shownSince.has_value());
        m_failures->setVisible(!m_failed.empty());
        setVisible(m_shownSince || !m_failed.empty());
    }

    void LoadingNotice::addFailure(const std::filesystem::path& model)
    {
        if(std::ranges::find(m_failed, model) != m_failed.end())
            return;

        m_failed.push_back(model);
        const std::string name = core::toUtf8(model.filename());

        if(m_failed.size() == 1)
        {
            m_failureText->setText("Could not load " + name);
            m_failures->setTooltip(name);
            return;
        }

        m_failureText->setText(std::format("Could not load {} files", m_failed.size()));
        m_failures->setTooltip(m_failures->getTooltip() + "\n" + name);
    }

    bool LoadingNotice::showsProgress() const
    {
        return m_shownSince.has_value();
    }

    void LoadingNotice::showProgress(const engine::LoadProgress& progress)
    {
        const int percentage = static_cast<int>(progress.fraction * 100.0f);

        if(!progress.step.empty())
            m_step->setText(progress.step);

        m_percent->setText(std::format("{}%", percentage));
        m_bar->setValue(progress.fraction);
    }

    void LoadingNotice::closeFailures()
    {
        m_failed.clear();
    }
} //namespace vlx::editor
