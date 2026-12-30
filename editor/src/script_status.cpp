#include "script_status.hpp"

#include "icons.hpp"

#include <format>

namespace vlx::editor
{
    ScriptStatus::ScriptStatus()
    {
        setLayout({ui::Direction::Row, 0.0f, {}, ui::Align::Center});

        m_progress = &add<ui::Label>("");
        m_progress->setStyle(ui::TextStyle::Dim);
        m_progress->setElide(ui::Elide::End);
        m_progress->setStretch(1.0f);
        m_progress->setVisible(false);

        m_errors = &add<ui::Button>("");
        m_errors->setIcon(icons::drawScript);
        m_errors->setTooltip("Play needs working scripts.\nClick to see what is wrong.");
        m_errors->setVisible(false);
        m_errors->onClicked = [this]
        {
            if(onErrorsClicked)
                onErrorsClicked();
        };
    }

    void ScriptStatus::show(const ProjectScripts& scripts)
    {
        using State = ProjectScripts::State;

        const State state = scripts.getState();
        m_progress->setVisible(state == State::Building || state == State::WaitsForStop);
        m_errors->setVisible(state == State::Failed);

        if(state == State::Building)
        {
            m_progress->setText("Building scripts...");
            m_progress->setTooltip("You can go on working.\nPlay starts when the scripts are ready.");
        }
        else if(state == State::WaitsForStop)
        {
            m_progress->setText("New scripts on Stop");
            m_progress->setTooltip("Your scripts are built.\nThe running game keeps the old ones, the next Play uses the new ones.");
        }
        else if(state == State::Failed)
        {
            const size_t count = scripts.getErrors().size();
            m_errors->setText(std::format("{} script {}", count, count == 1 ? "error" : "errors"));
        }
    }
} //namespace vlx::editor
