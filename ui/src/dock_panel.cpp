#include "vellumix/ui/dock_panel.hpp"

#include "dock_layout.hpp"

#include "vellumix/ui/action.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/dock_area.hpp"

#include <algorithm>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr math::Vec2 k_defaultSize(280.0f, 220.0f);
    } //namespace

    DockPanel::DockPanel(DockArea& area, std::string title, DockSide side) : m_area(&area), m_name(title), m_title(std::move(title)), m_side(side)
    {
        std::ranges::replace(m_name, '\n', ' ');
        setLayout({Direction::Column});

        m_content = &add<Widget>();
        m_content->setStretch(1.0f);
        m_content->setLayout({Direction::Column});
    }

    DockPanel::~DockPanel()
    {
        if(m_area)
            m_area->forget(*this);
    }

    void DockPanel::open()
    {
        m_area->open(*this);
    }

    void DockPanel::close()
    {
        m_area->close(*this);
    }

    void DockPanel::setTitle(std::string title)
    {
        if(title == m_title)
            return;

        m_title = std::move(title);
        m_toggleAction->setText(m_title);
        requestLayout();
    }

    void DockPanel::setClosable(bool closable)
    {
        if(closable == m_closable)
            return;

        m_closable = closable;
        requestLayout();
    }

    void DockPanel::setMain(bool main)
    {
        if(main == m_main)
            return;

        m_main = main;
        requestLayout();
    }

    void DockPanel::setTemporary(bool temporary)
    {
        m_temporary = temporary;
    }

    void DockPanel::setCollapsed(bool collapsed)
    {
        if(collapsed == m_collapsed)
            return;

        m_collapsed = collapsed;
        m_area->showChanges();
    }

    Widget& DockPanel::getContent()
    {
        return *m_content;
    }

    Action& DockPanel::getToggleAction()
    {
        return *m_toggleAction;
    }

    const std::string& DockPanel::getName() const
    {
        return m_name;
    }

    const std::string& DockPanel::getTitle() const
    {
        return m_title;
    }

    bool DockPanel::isOpen() const
    {
        return m_area->m_layout->isOpen(*this);
    }

    bool DockPanel::isClosable() const
    {
        return m_closable;
    }

    bool DockPanel::isMain() const
    {
        return m_main;
    }

    bool DockPanel::isTemporary() const
    {
        return m_temporary;
    }

    bool DockPanel::isCollapsed() const
    {
        return m_collapsed;
    }

    math::Vec2 DockPanel::measure() const
    {
        return k_defaultSize;
    }

    void DockPanel::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        canvas.drawRect({}, getSize(), theme.popup, theme.radius);
    }

    bool DockPanel::clipsChildren() const
    {
        return true;
    }

    bool DockPanel::acceptsFocus() const
    {
        return true;
    }

    bool DockPanel::acceptsTabFocus() const
    {
        return false;
    }
} //namespace vlx::ui
