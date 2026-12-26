#include "projects_page.hpp"

#include "project_row.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/project/project.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/separator.hpp"

#include <algorithm>
#include <format>
#include <string_view>
#include <utility>

namespace vlx::folio
{
    namespace
    {
        constexpr const char* k_notSaved = "The change to the project list could not be saved";

        char toLower(char character)
        {
            return character >= 'A' && character <= 'Z' ? static_cast<char>(character + ('a' - 'A')) : character;
        }

        bool contains(std::string_view text, std::string_view part)
        {
            return !std::ranges::search(text, part, {}, toLower, toLower).empty() || part.empty();
        }

        bool matches(const ProjectEntry& entry, std::string_view search)
        {
            std::filesystem::path file = entry.file;
            return contains(entry.name, search) || contains(core::toUtf8(file.make_preferred()), search);
        }
    } //namespace

    ProjectsPage::ProjectsPage(ProjectList& projects, EditorLauncher& launcher, const ui::Font& titleFont)
        : m_projects(projects), m_launcher(launcher), m_titleFont(titleFont)
    {
        setLayout({.direction = ui::Direction::Column, .gap = 16.0f, .padding = {40.0f, 24.0f}});

        auto& header = add<ui::Widget>();
        header.setLayout({.direction = ui::Direction::Row, .gap = 12.0f, .align = ui::Align::Center});

        auto& title = header.add<ui::Label>("Projects");
        title.setFont(titleFont);
        title.setStyle(ui::TextStyle::Accent);
        title.setStretch(1.0f);

        m_search = &header.add<ui::TextField>();
        m_search->setSize({300.0f, 0.0f});
        m_search->setPlaceholder("Search projects");
        m_search->onChanged = [this](const std::string&)
        {
            m_list->setScroll(0.0f);
            m_rowsChanged = true;
        };

        header.add<ui::Button>("New project").onClicked = [this]
        {
            askForNew();
        };

        m_list = &add<ui::ScrollArea>();
        m_list->setStretch(1.0f);
        m_list->getContent().setLayout({.direction = ui::Direction::Column, .gap = 8.0f});

        m_empty = &add<ui::Widget>();
        m_empty->setLayout({.direction = ui::Direction::Column, .gap = 8.0f, .align = ui::Align::Center});
        m_empty->setStretch(1.0f);
        m_empty->add<ui::Widget>().setStretch(1.0f);

        m_emptyTitle = &m_empty->add<ui::Label>("");
        m_emptyTitle->setFont(titleFont);

        m_emptyText = &m_empty->add<ui::Label>("");
        m_emptyText->setStyle(ui::TextStyle::Dim);

        m_empty->add<ui::Widget>().setStretch(1.0f);

        add<ui::Separator>();

        m_status = &add<ui::Label>("");
        m_status->setElide(ui::Elide::End);

        m_removeDialog = &add<ui::Dialog>("Remove project?");
        m_removeDialog->setTitleFont(titleFont);
        m_removeDialog->addButton("Cancel").onClicked = [this]
        {
            m_removeDialog->close();
        };
        m_removeDialog->addButton("Remove").onClicked = [this]
        {
            m_removeDialog->close();
            m_message = m_projects.remove(m_removedFile) ? "" : k_notSaved;
            m_rowsChanged = true;
        };

        m_newDialog = &add<NewProjectDialog>(titleFont);
        m_newDialog->onCreated = [this](const project::Project& project)
        {
            addCreated(project);
        };
    }

    void ProjectsPage::update()
    {
        if(m_rowsChanged)
            rebuildRows();

        const bool canOpen = m_launcher.getState() != EditorLauncher::State::Running;

        for(ProjectRow* row : m_rows)
            row->update(canOpen);

        updateStatus();
    }

    void ProjectsPage::setMessage(std::string message)
    {
        m_message = std::move(message);
    }

    void ProjectsPage::open(const std::filesystem::path& file)
    {
        m_message.clear();
        m_rowsChanged = true;

        project::Project project;

        if(!project::loadProject(file, project))
        {
            m_message = std::format("Could not read {}", core::toUtf8(file.filename()));
            return;
        }

        m_launcher.open(project);

        if(m_launcher.getState() == EditorLauncher::State::Running)
        {
            m_projects.add(project);
            m_projects.markOpened(project.file);
            m_list->setScroll(0.0f);
        }
    }

    void ProjectsPage::askForNew()
    {
        const std::vector<ProjectEntry>& entries = m_projects.getEntries();
        m_newDialog->ask(entries.empty() ? std::filesystem::path() : entries.front().file.parent_path().parent_path());
    }

    void ProjectsPage::addCreated(const project::Project& project)
    {
        const bool saved = m_projects.add(project);

        m_search->setText("");
        m_list->setScroll(0.0f);
        m_rowsChanged = true;

        if(m_launcher.getState() != EditorLauncher::State::Running)
            open(project.file);

        if(!saved)
            m_message = k_notSaved;
    }

    void ProjectsPage::askToRemove(const ProjectEntry& entry)
    {
        m_removedFile = entry.file;
        m_removeDialog->setText(std::format("Folio will forget \"{}\". Its files stay on disk.", entry.name));
        m_removeDialog->open();
    }

    void ProjectsPage::rebuildRows()
    {
        m_rowsChanged = false;

        for(ProjectRow* row : m_rows)
            row->deleteLater();

        m_rows.clear();

        for(const ProjectEntry& entry : m_projects.getEntries())
        {
            if(!matches(entry, m_search->getText()))
                continue;

            auto& row = m_list->getContent().add<ProjectRow>(entry, m_titleFont);
            row.onOpen = [this, file = entry.file]
            {
                open(file);
            };
            row.onRemove = [this, entry]
            {
                askToRemove(entry);
            };

            m_rows.push_back(&row);
        }

        const bool hasProjects = !m_projects.getEntries().empty();

        m_list->setVisible(!m_rows.empty());
        m_empty->setVisible(m_rows.empty());
        m_emptyTitle->setText(hasProjects ? "Nothing found" : "No projects yet");
        m_emptyText->setText(hasProjects ? "No project has this text in its name or path" : "Press \"New project\" to make one, or start Folio with the path of a .vlxproject file");
    }

    void ProjectsPage::updateStatus()
    {
        const EditorLauncher::State state = m_launcher.getState();
        const size_t total = m_projects.getEntries().size();

        ui::TextStyle style = ui::TextStyle::Dim;
        std::string text;

        if(!m_message.empty())
        {
            text = m_message;
            style = ui::TextStyle::Warning;
        }
        else if(state == EditorLauncher::State::Running)
        {
            text = "The editor is running";
        }
        else if(state == EditorLauncher::State::Failed)
        {
            text = "The editor stopped with an error. Log: " VLX_FOLIO_EDITOR_LOG;
            style = ui::TextStyle::Warning;
        }
        else if(total > m_rows.size())
        {
            text = std::format("{} of {} projects", m_rows.size(), total);
        }
        else if(total > 0)
        {
            text = total == 1 ? "1 project" : std::format("{} projects", total);
        }

        m_status->setText(std::move(text));
        m_status->setStyle(style);
    }
} //namespace vlx::folio
