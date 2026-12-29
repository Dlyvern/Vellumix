#ifndef VLX_UI_DOCK_PANEL_HPP
#define VLX_UI_DOCK_PANEL_HPP

#include "dock_side.hpp"
#include "widget.hpp"

#include <functional>
#include <string>

namespace vlx::ui
{
    class DockArea;

    class DockPanel : public Widget
    {
    public:
        DockPanel(DockArea& area, std::string title, DockSide side);
        ~DockPanel() override;

        void open();
        void close();
        void setTitle(std::string title);
        void setClosable(bool closable);
        void setMain(bool main);
        void setTemporary(bool temporary);
        void setCollapsed(bool collapsed);

        Widget& getContent();
        Action& getToggleAction();
        const std::string& getName() const;
        const std::string& getTitle() const;
        bool isOpen() const;
        bool isClosable() const;
        bool isMain() const;
        bool isTemporary() const;
        bool isCollapsed() const;

        std::function<bool()> canClose;
        std::function<void()> onClosed;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        bool clipsChildren() const override;
        bool acceptsFocus() const override;
        bool acceptsTabFocus() const override;

    private:
        friend class DockArea;

        DockArea* m_area{nullptr};
        Action* m_toggleAction{nullptr};
        Widget* m_content{nullptr};
        std::string m_name;
        std::string m_title;
        DockSide m_side{DockSide::Center};
        bool m_closable{true};
        bool m_main{false};
        bool m_temporary{false};
        bool m_collapsed{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_DOCK_PANEL_HPP
