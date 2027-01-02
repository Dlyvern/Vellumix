#ifndef VLX_FOLIO_PROJECTS_PAGE_HPP
#define VLX_FOLIO_PROJECTS_PAGE_HPP

#include "editor_launcher.hpp"
#include "new_project_dialog.hpp"
#include "notice_bar.hpp"
#include "project_details.hpp"
#include "project_item.hpp"
#include "project_list.hpp"
#include "settings.hpp"
#include "settings_dialog.hpp"

#include "vellumix/project/project.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/widget.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace vlx::folio
{
    class ProjectsPage : public ui::Widget
    {
    public:
        ProjectsPage(ProjectList& projects, EditorLauncher& launcher, SettingsFile& settings, const ui::Font& titleFont);

        void update();
        void checkFiles();
        void setMessage(std::string message);
        void addExisting(const std::filesystem::path& file);
        void setChosenFolder(const std::filesystem::path& folder);

        std::function<void()> onOpened;
        std::function<void()> onAddRequested;
        std::function<void(const std::filesystem::path& startFolder)> onFolderRequested;

    protected:
        bool acceptsFocus() const override;
        bool acceptsTabFocus() const override;
        bool onKeyPress(const ui::KeyEvent& event) override;

    private:
        void addHeader(const ui::Font& titleFont);
        void addProjects(const ui::Font& titleFont);
        void addEmptyText(const ui::Font& titleFont);
        void addDialogs(const ui::Font& titleFont);
        ProjectItem& addItem(const ProjectEntry& entry);

        void open(const std::filesystem::path& file);
        void openSelected();
        void askForNew();
        void askForExisting();
        void askForFolder(const std::filesystem::path& startFolder);
        void addCreated(const project::Project& project);
        void askToRemove();
        void removeSelected();
        void clearSearch();
        void closeNotice();
        void showSettings();
        bool isDialogOpen() const;

        void rebuildItems();
        void filterItems();
        void select(ProjectItem* item);
        void moveSelection(bool backwards, bool toEnd);
        void updateNotice();

        ProjectList& m_projects;
        EditorLauncher& m_launcher;
        SettingsFile& m_settings;

        ui::TextField* m_search{nullptr};
        NoticeBar* m_notice{nullptr};
        ui::Widget* m_content{nullptr};
        ui::ScrollArea* m_list{nullptr};
        ProjectDetails* m_details{nullptr};
        ui::Widget* m_empty{nullptr};
        ui::Label* m_emptyTitle{nullptr};
        ui::Label* m_emptyText{nullptr};
        ui::Button* m_emptyButton{nullptr};
        ui::Dialog* m_removeDialog{nullptr};
        NewProjectDialog* m_newDialog{nullptr};
        SettingsDialog* m_settingsDialog{nullptr};

        std::vector<ProjectItem*> m_items;
        ProjectItem* m_selected{nullptr};
        std::filesystem::path m_selectedFile;
        std::string m_message;
        bool m_itemsChanged{true};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_PROJECTS_PAGE_HPP
