#include "new_project_dialog.hpp"

#include "vellumix/core/path.hpp"

#include <optional>
#include <utility>

namespace vlx::folio
{
    NewProjectDialog::NewProjectDialog(const ui::Font& titleFont) : ui::Dialog("New project")
    {
        constexpr float k_width = 560.0f;
        constexpr float k_contentHeight = 98.0f;
        constexpr float k_gap = 8.0f;

        setTitleFont(titleFont);
        setWidth(k_width);
        setContentHeight(k_contentHeight);
        getContent().setLayout({.direction = ui::Direction::Column, .gap = k_gap});

        m_name = &addField(addRow("Name"), "Project name");

        auto& folderRow = addRow("Folder");
        m_folder = &addField(folderRow, "Where the project folder goes");

        auto& browse = folderRow.add<ui::Button>("Browse");
        browse.setTooltip("Choose the folder");
        browse.onClicked = [this]
        {
            if(onBrowse)
                onBrowse(core::fromUtf8(m_folder->getText()));
        };

        m_note = &getContent().add<ui::Label>("");

        addButton("Cancel").onClicked = [this]
        {
            close();
        };

        m_create = &addButton("Create");
        m_create->onClicked = [this]
        {
            create();
        };
    }

    void NewProjectDialog::ask(std::filesystem::path folder)
    {
        m_name->setText("");
        m_folder->setText(core::toUtf8(folder.make_preferred()));
        showState();
        open();
        m_name->requestFocus();
    }

    void NewProjectDialog::setFolder(std::filesystem::path folder)
    {
        m_folder->setText(core::toUtf8(folder.make_preferred()));
        showState();

        if(m_name->getText().empty())
            m_name->requestFocus();
        else
            m_folder->requestFocus();
    }

    ui::Widget& NewProjectDialog::addRow(std::string label)
    {
        constexpr float k_labelWidth = 52.0f;
        constexpr float k_gap = 8.0f;

        auto& row = getContent().add<ui::Widget>();
        row.setLayout({.direction = ui::Direction::Row, .gap = k_gap, .align = ui::Align::Center});
        row.add<ui::Label>(std::move(label)).setSize({k_labelWidth, 0.0f});
        return row;
    }

    ui::TextField& NewProjectDialog::addField(ui::Widget& row, std::string placeholder)
    {
        auto& field = row.add<ui::TextField>();
        field.setStretch(1.0f);
        field.setPlaceholder(std::move(placeholder));
        field.onChanged = [this](const std::string&)
        {
            showState();
        };
        field.onSubmitted = [this](const std::string&)
        {
            create();
        };

        return field;
    }

    NewProject NewProjectDialog::getProject() const
    {
        return {m_name->getText(), core::fromUtf8(m_folder->getText())};
    }

    void NewProjectDialog::create()
    {
        showState();

        if(!m_create->isEnabled())
            return;

        const std::optional<project::Project> project = getProject().create();

        if(!project)
        {
            showNote("The project could not be created in this folder", ui::TextStyle::Warning);
            return;
        }

        close();

        if(onCreated)
            onCreated(*project);
    }

    void NewProjectDialog::showState()
    {
        using State = NewProject::State;

        const NewProject project = getProject();
        const State state = project.getState();

        m_create->setEnabled(state == State::Ready);

        switch(state)
        {
            case State::NoName:
                showNote("Type a name for the project", ui::TextStyle::Dim);
                break;

            case State::BadName:
                showNote("This name cannot be used for a folder", ui::TextStyle::Warning);
                break;

            case State::NoFolder:
                showNote("Type or choose the folder the project should go into", ui::TextStyle::Dim);
                break;

            case State::BadFolder:
                showNote("Type the full path of a folder", ui::TextStyle::Warning);
                break;

            case State::Taken:
                showNote("There is already a folder with this name", ui::TextStyle::Warning);
                break;

            case State::Ready:
                showNote(core::toUtf8(project.getFile()), ui::TextStyle::Dim, ui::Elide::Start);
                break;
        }
    }

    void NewProjectDialog::showNote(std::string text, ui::TextStyle style, ui::Elide elide)
    {
        m_note->setText(std::move(text));
        m_note->setStyle(style);
        m_note->setElide(elide);
    }
} //namespace vlx::folio
