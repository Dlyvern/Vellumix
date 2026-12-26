#ifndef VLX_FOLIO_PROJECTS_PAGE_HPP
#define VLX_FOLIO_PROJECTS_PAGE_HPP

#include "editor_launcher.hpp"
#include "new_project_dialog.hpp"
#include "project_list.hpp"

#include "vellumix/project/project.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/widget.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace vlx::folio
{
    class ProjectRow;

    class ProjectsPage : public ui::Widget
    {
    public:
        ProjectsPage(ProjectList& projects, EditorLauncher& launcher, const ui::Font& titleFont);

        void update();
        void setMessage(std::string message);

    private:
        void open(const std::filesystem::path& file);
        void askForNew();
        void addCreated(const project::Project& project);
        void askToRemove(const ProjectEntry& entry);
        void rebuildRows();
        void updateStatus();

        ProjectList& m_projects;
        EditorLauncher& m_launcher;
        const ui::Font& m_titleFont;

        ui::TextField* m_search{nullptr};
        ui::ScrollArea* m_list{nullptr};
        ui::Widget* m_empty{nullptr};
        ui::Label* m_emptyTitle{nullptr};
        ui::Label* m_emptyText{nullptr};
        ui::Label* m_status{nullptr};
        ui::Dialog* m_removeDialog{nullptr};
        NewProjectDialog* m_newDialog{nullptr};

        std::vector<ProjectRow*> m_rows;
        std::filesystem::path m_removedFile;
        std::string m_message;
        bool m_rowsChanged{true};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_PROJECTS_PAGE_HPP
