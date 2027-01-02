#ifndef VLX_FOLIO_PROJECT_DETAILS_HPP
#define VLX_FOLIO_PROJECT_DETAILS_HPP

#include "project_item.hpp"
#include "project_list.hpp"

#include "vellumix/project/project.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/image.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/widget.hpp"

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace vlx::folio
{
    class ProjectDetails : public ui::Widget
    {
    public:
        explicit ProjectDetails(const ui::Font& titleFont);

        void show(const ProjectItem& item);
        void update(ProjectState state, const project::Project* running);
        void setOpenStyle(ui::ButtonStyle style);
        void openMenuAt(math::Vec2 rootPosition);

        std::function<void()> onOpen;
        std::function<void()> onRemove;

    protected:
        void onLayout() override;

    private:
        class Fade;

        void showLetter();
        void addMenu(ui::Button& button);
        std::string getFolder() const;
        std::string getInfo() const;

        const ui::Font& m_titleFont;
        std::map<std::string, std::unique_ptr<const ui::Font>> m_letterFonts;

        ui::Image* m_picture{nullptr};
        Fade* m_fade{nullptr};
        ui::Label* m_name{nullptr};
        ui::Label* m_path{nullptr};
        ui::Label* m_info{nullptr};
        ui::Button* m_more{nullptr};
        ui::Menu* m_menu{nullptr};
        ui::MenuItem* m_showInFolder{nullptr};
        ui::Button* m_open{nullptr};

        ProjectEntry m_entry;
        std::string m_engineVersion;
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_PROJECT_DETAILS_HPP
