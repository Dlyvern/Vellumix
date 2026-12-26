#ifndef VLX_FOLIO_PROJECT_ITEM_HPP
#define VLX_FOLIO_PROJECT_ITEM_HPP

#include "project_list.hpp"

#include "vellumix/project/project.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/widget.hpp"

#include <functional>

namespace vlx::folio
{
    enum class ProjectState
    {
        Ready,
        Missing,
        Running
    };

    class ProjectItem : public ui::Widget
    {
    public:
        explicit ProjectItem(const ProjectEntry& entry);

        void checkFile();
        void update(const project::Project* running);
        void setSelected(bool selected);

        const ProjectEntry& getEntry() const;
        ProjectState getState() const;
        bool isFound() const;

        std::function<void()> onSelected;
        std::function<void()> onActivated;
        std::function<void(math::Vec2 rootPosition)> onMenuWanted;

    protected:
        void onDraw(ui::Canvas& canvas) override;
        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMousePress(math::Vec2 position) override;
        void onDoubleClick(math::Vec2 position) override;
        bool onRightClick(math::Vec2 position) override;

    private:
        void setState(ProjectState state);

        ProjectEntry m_entry;
        ui::Label* m_note{nullptr};
        ProjectState m_state{ProjectState::Ready};
        bool m_found{true};
        bool m_selected{false};
        bool m_hovered{false};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_PROJECT_ITEM_HPP
