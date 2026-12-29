#include "vellumix/ui/popup.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/root.hpp"
#include "vellumix/ui/scroll_area.hpp"

#include <algorithm>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_padding = 4.0f;
        constexpr float k_gap = 4.0f;
        constexpr float k_margin = 4.0f;
        constexpr float k_overlap = 2.0f;
        constexpr float k_barSpace = 16.0f;
    } //namespace

    Popup::Popup()
    {
        m_area = &add<ScrollArea>();
        setFloating(true);
        setVisible(false);
    }

    void Popup::openAt(math::Vec2 position)
    {
        m_point = getParent() ? getParent()->getRootPosition() + position : position;
        open(Placement::At);
    }

    void Popup::openBelow()
    {
        open(Placement::Below);
    }

    void Popup::openBeside()
    {
        open(Placement::Beside);
    }

    void Popup::close()
    {
        if(Root* root = findRoot())
            root->closePopup(*this);
    }

    void Popup::setMinWidth(float width)
    {
        if(width == m_minWidth)
            return;

        m_minWidth = width;
        requestLayout();
    }

    void Popup::setMaxHeight(float height)
    {
        if(height == m_maxHeight)
            return;

        m_maxHeight = height;
        requestLayout();
    }

    Widget& Popup::getContent()
    {
        return m_area->getContent();
    }

    float Popup::getMinWidth() const
    {
        return m_minWidth;
    }

    float Popup::getMaxHeight() const
    {
        return m_maxHeight;
    }

    bool Popup::isOpen() const
    {
        return isVisible();
    }

    math::Vec2 Popup::getMousePosition() const
    {
        const Root* root = findRoot();
        return root ? root->m_mouse : math::Vec2(0.0f);
    }

    bool Popup::isPopup() const
    {
        return true;
    }

    math::Vec2 Popup::measure() const
    {
        const math::Vec2 size = m_area->getPreferredSize() + math::Vec2(k_padding * 2.0f);
        return {std::max(size.x, m_minWidth), size.y};
    }

    void Popup::onLayout()
    {
        place(*m_area, math::Vec2(k_padding), glm::max(getSize() - math::Vec2(k_padding * 2.0f), math::Vec2(0.0f)));
    }

    void Popup::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        canvas.drawRect({}, getSize(), theme.popup, theme.radius);
        canvas.drawBorder({}, getSize(), theme.popupBorder, 1.0f, theme.radius);
    }

    bool Popup::onScroll(math::Vec2 position, float delta)
    {
        return true;
    }

    bool Popup::onRightClick(math::Vec2 position)
    {
        return true;
    }

    bool Popup::onKeyPress(const KeyEvent& event)
    {
        if(event.key == platform::Key::Escape && !event.repeated)
            close();

        return event.key != platform::Key::Tab;
    }

    Root* Popup::findRoot() const
    {
        Widget* widget = getParent();

        while(widget && widget->getParent())
            widget = widget->getParent();

        return dynamic_cast<Root*>(widget);
    }

    void Popup::open(Placement placement)
    {
        Root* root = findRoot();

        if(!root)
            return;

        if(onOpening)
            onOpening();

        m_placement = placement;
        root->openPopup(*this);
        onOpened();
    }

    void Popup::arrange(math::Vec2 area)
    {
        const math::Vec2 anchor = getParent()->getRootPosition();
        const math::Vec2 anchorEnd = anchor + getParent()->getSize();

        math::Vec2 size = getPreferredSize();
        float height = std::min({size.y, m_maxHeight, area.y - k_margin * 2.0f});
        math::Vec2 position(0.0f);

        if(m_placement == Placement::Below)
        {
            const float below = area.y - k_margin - anchorEnd.y - k_gap;
            const float above = anchor.y - k_gap - k_margin;
            const bool fitsBelow = height <= below || below >= above;

            height = std::min(height, std::max(below, above));
            position = {anchor.x, fitsBelow ? anchorEnd.y + k_gap : anchor.y - k_gap - height};
        }

        if(height < size.y)
            size = {size.x + k_barSpace, std::max(height, 0.0f)};

        if(m_placement == Placement::At)
        {
            position = m_point;

            if(position.x + size.x > area.x - k_margin)
                position.x -= size.x;

            if(position.y + size.y > area.y - k_margin)
                position.y -= size.y;
        }
        else if(m_placement == Placement::Beside)
        {
            position = {anchorEnd.x + k_padding - k_overlap, anchor.y - k_padding};

            if(position.x + size.x > area.x - k_margin)
                position.x = anchor.x - k_padding + k_overlap - size.x;
        }

        const math::Vec2 last = glm::max(area - size - math::Vec2(k_margin), math::Vec2(k_margin));
        place(*this, glm::round(glm::clamp(position, math::Vec2(k_margin), last)), size);
    }
} //namespace vlx::ui
