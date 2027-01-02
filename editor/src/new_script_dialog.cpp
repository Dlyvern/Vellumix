#include "new_script_dialog.hpp"

#include <format>
#include <optional>
#include <utility>

namespace vlx::editor
{
    NewScriptDialog::NewScriptDialog() : ui::Dialog("New Script")
    {
        constexpr float k_contentHeight = 62.0f;
        constexpr float k_gap = 8.0f;

        setContentHeight(k_contentHeight);
        onCancelled = [this] { close(); };
        addButton("Cancel").onClicked = onCancelled;

        m_create = &addButton("Create");
        m_create->setStyle(ui::ButtonStyle::Accent);
        m_create->onClicked = [this] { create(); };

        ui::Widget& content = getContent();
        content.setLayout({ui::Direction::Column, k_gap});

        m_name = &content.add<ui::TextField>();
        m_name->setPlaceholder("Script name");
        m_name->onChanged = [this](const std::string&) { checkName(); };
        m_name->onSubmitted = [this](const std::string&) { create(); };

        m_note = &content.add<ui::Label>("");
        m_note->setElide(ui::Elide::End);
    }

    void NewScriptDialog::show(project::Project& project)
    {
        m_project = &project;
        m_name->setText("");
        checkName();

        open();
        m_name->requestFocus();
    }

    void NewScriptDialog::checkName()
    {
        using State = NewScript::State;

        const NewScript script(m_name->getText(), *m_project);
        const State state = script.getState();

        switch(state)
        {
            case State::NoName:
                setNote("Type a name, for example DoorOpener", ui::TextStyle::Dim);
                break;

            case State::BadName:
                setNote("Use a name that is allowed for a class in C++", ui::TextStyle::Warning);
                break;

            case State::Taken:
                setNote("This name is already taken in the scripts folder", ui::TextStyle::Warning);
                break;

            case State::Ready:
                setNote(std::format("Saved as scripts/{} and .hpp", script.getSource()), ui::TextStyle::Dim);
                break;
        }

        m_create->setEnabled(state == State::Ready);
    }

    void NewScriptDialog::create()
    {
        checkName();

        if(!m_create->isEnabled())
            return;

        const std::optional<NewScript::Created> script = NewScript(m_name->getText(), *m_project).create();

        if(!script)
        {
            setNote("The script could not be created. The log says why.", ui::TextStyle::Warning);
            return;
        }

        close();

        if(onCreated)
            onCreated(*script);
    }

    void NewScriptDialog::setNote(std::string text, ui::TextStyle style)
    {
        m_note->setText(std::move(text));
        m_note->setStyle(style);
    }
} //namespace vlx::editor
