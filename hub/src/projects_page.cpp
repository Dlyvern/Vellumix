#include "projects_page.hpp"

#include "icons.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/project/project.hpp"
#include "vellumix/ui/key_event.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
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

    ProjectsPage::ProjectsPage(ProjectList& projects, EditorLauncher& launcher, SettingsFile& settings, const ui::Font& titleFont)
        : m_projects(projects), m_launcher(launcher), m_settings(settings)
    {
        setLayout({.direction = ui::Direction::Column, .gap = 16.0f, .padding = {40.0f, 24.0f}});

        addHeader(titleFont);

        m_notice = &add<NoticeBar>();
        m_notice->onClosed = [this]
        {
            closeNotice();
        };
        m_notice->onAccepted = [this]
        {
            open(m_launcher.getProject().file);
        };

        addProjects(titleFont);
        addEmptyText(titleFont);
        addDialogs(titleFont);
    }

    void ProjectsPage::update()
    {
        if(m_itemsChanged)
            rebuildItems();

        const bool isRunning = m_launcher.getState() == EditorLauncher::State::Running;
        const project::Project* running = isRunning ? &m_launcher.getProject() : nullptr;

        for(ProjectItem* item : m_items)
            item->update(running);

        if(m_selected)
            m_details->update(m_selected->getState(), running);

        updateNotice();

        if(!m_search->isFocused() && !isDialogOpen())
            requestFocus();
    }

    void ProjectsPage::checkFiles()
    {
        if(m_projects.reloadIfChanged())
            m_itemsChanged = true;

        for(ProjectItem* item : m_items)
            item->checkFile();

        if(m_selected)
            m_details->show(*m_selected);
    }

    void ProjectsPage::setMessage(std::string message)
    {
        m_message = std::move(message);
    }

    void ProjectsPage::addExisting(const std::filesystem::path& file)
    {
        project::Project project;

        if(!project::loadProject(file, project))
        {
            m_message = std::format("Could not read {}", core::toUtf8(file));
            return;
        }

        m_message = m_projects.add(project) ? "" : k_notSaved;
        m_selectedFile = project.file.lexically_normal();
        m_search->setText("");
        m_itemsChanged = true;
    }

    void ProjectsPage::setChosenFolder(const std::filesystem::path& folder)
    {
        if(m_newDialog->isOpen())
            m_newDialog->setFolder(folder);
        else if(m_settingsDialog->isOpen())
            m_settingsDialog->setFolder(folder);
    }

    bool ProjectsPage::acceptsFocus() const
    {
        return true;
    }

    bool ProjectsPage::acceptsTabFocus() const
    {
        return false;
    }

    bool ProjectsPage::onKeyPress(const ui::KeyEvent& event)
    {
        using platform::Key;

        if(event.key == Key::Up || event.key == Key::Down)
        {
            moveSelection(event.key == Key::Up, false);
            return true;
        }

        if(event.repeated)
            return false;

        if(event.control)
        {
            if(event.key == Key::F)
            {
                m_search->requestFocus();
                m_search->selectAll();
                return true;
            }

            if(event.key == Key::N)
            {
                askForNew();
                return true;
            }

            if(event.key == Key::O)
            {
                askForExisting();
                return true;
            }

            if(event.key == Key::Comma)
            {
                showSettings();
                return true;
            }

            return false;
        }

        switch(event.key)
        {
            case Key::Home:
            case Key::End:
                moveSelection(event.key == Key::Home, true);
                return true;

            case Key::Enter:
            case Key::NumpadEnter:
                openSelected();
                return true;

            case Key::Delete:
                askToRemove();
                return true;

            case Key::Escape:
                clearSearch();
                return true;

            default:
                return false;
        }
    }

    void ProjectsPage::addHeader(const ui::Font& titleFont)
    {
        constexpr float k_searchWidth = 250.0f;

        auto& header = add<ui::Widget>();
        header.setLayout({.direction = ui::Direction::Row, .gap = 12.0f, .align = ui::Align::Center});

        auto& title = header.add<ui::Label>("Projects");
        title.setFont(titleFont);
        title.setStyle(ui::TextStyle::Accent);
        title.setStretch(1.0f);

        m_search = &header.add<ui::TextField>();
        m_search->setSize({k_searchWidth, 0.0f});
        m_search->setTooltip("Search by name or path (Ctrl+F)");
        m_search->onChanged = [this](const std::string&)
        {
            filterItems();
        };

        auto& existingButton = header.add<ui::Button>("Add existing");
        existingButton.setTooltip("Add a project that is already on this computer (Ctrl+O)");
        existingButton.onClicked = [this]
        {
            askForExisting();
        };

        auto& newButton = header.add<ui::Button>("New project");
        newButton.setTooltip("Make a new project (Ctrl+N)");
        newButton.onClicked = [this]
        {
            askForNew();
        };

        auto& settingsButton = header.add<ui::Button>("");
        settingsButton.setIcon(icons::drawGear);
        settingsButton.setTooltip("Settings (Ctrl+,)");
        settingsButton.onClicked = [this]
        {
            showSettings();
        };
    }

    void ProjectsPage::addProjects(const ui::Font& titleFont)
    {
        constexpr float k_listWidth = 248.0f;

        m_content = &add<ui::Widget>();
        m_content->setLayout({.direction = ui::Direction::Row, .gap = 16.0f});
        m_content->setStretch(1.0f);

        m_list = &m_content->add<ui::ScrollArea>();
        m_list->setSize({k_listWidth, 0.0f});
        m_list->getContent().setLayout({.direction = ui::Direction::Column, .gap = 4.0f});

        m_details = &m_content->add<ProjectDetails>(titleFont);
        m_details->setStretch(1.0f);
        m_details->onOpen = [this]
        {
            openSelected();
        };
        m_details->onRemove = [this]
        {
            askToRemove();
        };
    }

    void ProjectsPage::addEmptyText(const ui::Font& titleFont)
    {
        m_empty = &add<ui::Widget>();
        m_empty->setLayout({.direction = ui::Direction::Column, .gap = 12.0f, .align = ui::Align::Center});
        m_empty->setStretch(1.0f);
        m_empty->add<ui::Widget>().setStretch(1.0f);

        m_emptyTitle = &m_empty->add<ui::Label>("");
        m_emptyTitle->setFont(titleFont);

        m_emptyText = &m_empty->add<ui::Label>("");
        m_emptyText->setStyle(ui::TextStyle::Dim);

        m_emptyButton = &m_empty->add<ui::Button>("");
        m_emptyButton->onClicked = [this]
        {
            if(m_items.empty())
                askForNew();
            else
                clearSearch();
        };

        m_empty->add<ui::Widget>().setStretch(1.0f);
    }

    void ProjectsPage::addDialogs(const ui::Font& titleFont)
    {
        m_removeDialog = &add<ui::Dialog>("Remove project?");
        m_removeDialog->setTitleFont(titleFont);
        m_removeDialog->addButton("Cancel").onClicked = [this]
        {
            m_removeDialog->close();
        };
        m_removeDialog->addButton("Remove").onClicked = [this]
        {
            m_removeDialog->close();
            removeSelected();
        };

        m_newDialog = &add<NewProjectDialog>(titleFont);
        m_newDialog->onCreated = [this](const project::Project& project)
        {
            addCreated(project);
        };
        m_newDialog->onBrowse = [this](const std::filesystem::path& startFolder)
        {
            askForFolder(startFolder);
        };

        m_settingsDialog = &add<SettingsDialog>(titleFont);
        m_settingsDialog->onSaved = [this](const Settings& settings)
        {
            m_message = m_settings.change(settings) ? "" : "The settings could not be saved";
        };
        m_settingsDialog->onBrowse = [this](const std::filesystem::path& startFolder)
        {
            askForFolder(startFolder);
        };
    }

    ProjectItem& ProjectsPage::addItem(const ProjectEntry& entry)
    {
        auto& item = m_list->getContent().add<ProjectItem>(entry);
        item.onSelected = [this, &item]
        {
            select(&item);
        };
        item.onActivated = [this]
        {
            openSelected();
        };
        item.onMenuWanted = [this, &item](math::Vec2 rootPosition)
        {
            select(&item);
            m_details->openMenuAt(rootPosition);
        };

        m_items.push_back(&item);
        return item;
    }

    void ProjectsPage::open(const std::filesystem::path& file)
    {
        m_message.clear();
        m_launcher.forgetFailure();
        m_itemsChanged = true;

        project::Project project;

        if(!project::loadProject(file, project))
        {
            m_message = std::format("Could not read {}", core::toUtf8(file));
            return;
        }

        m_launcher.open(project);

        if(m_launcher.getState() != EditorLauncher::State::Running)
            return;

        m_selectedFile = project.file.lexically_normal();
        m_projects.add(project);
        m_projects.markOpened(project.file);

        if(onOpened)
            onOpened();
    }

    void ProjectsPage::openSelected()
    {
        if(m_selected && m_selected->getState() == ProjectState::Ready && m_launcher.getState() != EditorLauncher::State::Running)
            open(m_selected->getEntry().file);
    }

    void ProjectsPage::askForNew()
    {
        const std::vector<ProjectEntry>& entries = m_projects.getEntries();
        std::filesystem::path folder = m_settings.getSettings().projectFolder;

        if(folder.empty() && !entries.empty())
            folder = entries.front().file.parent_path().parent_path();

        m_newDialog->ask(std::move(folder));
    }

    void ProjectsPage::askForExisting()
    {
        if(onAddRequested)
            onAddRequested();
    }

    void ProjectsPage::askForFolder(const std::filesystem::path& startFolder)
    {
        if(onFolderRequested)
            onFolderRequested(startFolder);
    }

    void ProjectsPage::addCreated(const project::Project& project)
    {
        const bool saved = m_projects.add(project);

        m_selectedFile = project.file.lexically_normal();
        m_search->setText("");
        m_itemsChanged = true;

        if(m_launcher.getState() != EditorLauncher::State::Running)
            open(project.file);

        if(!saved)
            m_message = k_notSaved;
    }

    void ProjectsPage::askToRemove()
    {
        if(!m_selected)
            return;

        m_removeDialog->setText(std::format("Folio will forget \"{}\". Its files stay on disk.", m_selected->getEntry().name));
        m_removeDialog->open();
    }

    void ProjectsPage::removeSelected()
    {
        if(!m_selected)
            return;

        const ProjectItem* removed = m_selected;
        m_message = m_projects.remove(removed->getEntry().file) ? "" : k_notSaved;
        m_itemsChanged = true;

        moveSelection(false, false);

        if(m_selected == removed)
            moveSelection(true, false);
    }

    void ProjectsPage::clearSearch()
    {
        m_search->setText("");
        filterItems();
        requestFocus();
    }

    void ProjectsPage::closeNotice()
    {
        if(m_message.empty())
            m_launcher.forgetFailure();
        else
            m_message.clear();
    }

    void ProjectsPage::showSettings()
    {
        m_settingsDialog->show(m_settings.getSettings());
    }

    bool ProjectsPage::isDialogOpen() const
    {
        return m_removeDialog->isOpen() || m_newDialog->isOpen() || m_settingsDialog->isOpen();
    }

    void ProjectsPage::rebuildItems()
    {
        m_itemsChanged = false;

        for(ProjectItem* item : m_items)
            item->deleteLater();

        m_items.clear();
        m_selected = nullptr;

        for(const ProjectEntry& entry : m_projects.getEntries())
        {
            ProjectItem& item = addItem(entry);

            if(item.getEntry().file == m_selectedFile)
                select(&item);
        }

        if(m_items.empty())
            m_search->setPlaceholder("Search projects");
        else
            m_search->setPlaceholder(m_items.size() == 1 ? "Search 1 project" : std::format("Search {} projects", m_items.size()));

        filterItems();
    }

    void ProjectsPage::filterItems()
    {
        ProjectItem* first = nullptr;

        for(ProjectItem* item : m_items)
        {
            const bool matched = matches(item->getEntry(), m_search->getText());
            item->setVisible(matched);

            if(matched && !first)
                first = item;
        }

        if(!m_selected || !m_selected->isVisible())
            select(first);

        const bool hasProjects = !m_items.empty();

        m_search->setEnabled(hasProjects);
        m_content->setVisible(first != nullptr);
        m_empty->setVisible(first == nullptr);

        if(first)
        {
            m_selected->scrollIntoView();
            return;
        }

        m_emptyTitle->setText(hasProjects ? "Nothing found" : "No projects yet");
        m_emptyText->setText(hasProjects ? "No project has this text in its name or path" : "Make a new project, or add one that is already on this computer");
        m_emptyButton->setText(hasProjects ? "Clear search" : "New project");
        m_emptyButton->setStyle(hasProjects ? ui::ButtonStyle::Normal : ui::ButtonStyle::Accent);
    }

    void ProjectsPage::select(ProjectItem* item)
    {
        if(item == m_selected)
            return;

        if(m_selected)
            m_selected->setSelected(false);

        m_selected = item;

        if(!item)
            return;

        m_selectedFile = item->getEntry().file;
        item->setSelected(true);
        m_details->show(*item);
    }

    void ProjectsPage::moveSelection(bool backwards, bool toEnd)
    {
        std::vector<ProjectItem*> shown;
        std::ranges::copy_if(m_items, std::back_inserter(shown), &ProjectItem::isVisible);

        if(shown.empty())
            return;

        const auto current = std::ranges::find(shown, m_selected);
        const size_t last = shown.size() - 1;
        size_t index = backwards ? 0 : last;

        if(!toEnd && current != shown.end())
        {
            index = static_cast<size_t>(current - shown.begin());

            if(backwards)
                index -= index > 0 ? 1 : 0;
            else
                index = std::min(index + 1, last);
        }

        select(shown[index]);
        m_selected->scrollIntoView();
    }

    void ProjectsPage::updateNotice()
    {
        const EditorLauncher::State state = m_launcher.getState();
        const std::string& name = m_launcher.getProject().name;
        const bool failed = state == EditorLauncher::State::Failed || state == EditorLauncher::State::NotStarted;
        const bool canOpenAgain = failed && m_message.empty();

        if(!m_message.empty())
            m_notice->show(m_message);
        else if(state == EditorLauncher::State::Failed)
            m_notice->show("The editor stopped with an error", std::format("\"{}\" was open. Log: {}", name, core::toUtf8(m_launcher.getLogFile())), "Open again");
        else if(state == EditorLauncher::State::NotStarted)
            m_notice->show("The editor could not be started", core::toUtf8(m_launcher.getEditorFile()), "Try again");
        else
            m_notice->setVisible(false);

        m_details->setOpenStyle(canOpenAgain ? ui::ButtonStyle::Normal : ui::ButtonStyle::Accent);
    }
} //namespace vlx::folio
