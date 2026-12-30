#include "vellumix/ui/widget.hpp"

#include "vellumix/ui/action.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vlx::ui
{
    Widget::Widget() = default;

    Widget::~Widget() = default;

    Action& Widget::addAction(std::string text, Shortcut shortcut)
    {
        return *m_actions.emplace_back(std::make_unique<Action>(std::move(text), shortcut));
    }

    void Widget::removeAction(const Action& action)
    {
        std::erase_if(m_actions, [&action](const std::unique_ptr<Action>& owned) { return owned.get() == &action; });
    }

    const std::vector<std::unique_ptr<Action>>& Widget::getActions() const
    {
        return m_actions;
    }

    void Widget::deleteLater()
    {
        m_deleteLater = true;
        requestLayout();
    }

    void Widget::requestRedraw()
    {
        if(m_parent)
            m_parent->requestRedraw();
    }

    void Widget::requestLayout()
    {
        m_naturalSize.reset();
        m_needsLayout = true;

        if(m_parent)
            m_parent->requestLayout();
    }

    void Widget::requestFocus()
    {
        setFocused(this);
    }

    void Widget::raise()
    {
        if(!m_parent || m_parent->m_children.back().get() == this)
            return;

        auto& siblings = m_parent->m_children;
        const auto self = std::ranges::find(siblings, this, &std::unique_ptr<Widget>::get);

        if(self == siblings.end())
            return;

        std::rotate(self, self + 1, siblings.end());
        requestLayout();
    }

    void Widget::scrollIntoView()
    {
        reveal(*this);
    }

    void Widget::setPosition(math::Vec2 position)
    {
        if(position == m_position)
            return;

        m_position = position;
        requestRedraw();
    }

    void Widget::setSize(math::Vec2 size)
    {
        if(size == m_wantedSize)
            return;

        m_wantedSize = size;
        m_size = size;
        requestLayout();
    }

    void Widget::setVisible(bool visible)
    {
        if(visible == m_visible)
            return;

        m_visible = visible;
        requestLayout();
    }

    void Widget::setEnabled(bool enabled)
    {
        if(enabled == m_enabled)
            return;

        m_enabled = enabled;
        requestRedraw();
    }

    void Widget::setFont(const Font& font)
    {
        if(&font == m_font)
            return;

        m_font = &font;
        resetLayout();
        requestLayout();
    }

    void Widget::setTheme(const Theme& theme)
    {
        m_theme = std::make_unique<const Theme>(theme);
        requestRedraw();
    }

    void Widget::setTooltip(std::string text)
    {
        m_tooltip = std::move(text);
    }

    void Widget::setCursor(platform::CursorShape cursor)
    {
        m_cursor = cursor;
    }

    void Widget::setIgnoresMouse(bool ignoresMouse)
    {
        m_ignoresMouse = ignoresMouse;
    }

    void Widget::setLayout(const Layout& layout)
    {
        m_layout = layout;
        requestLayout();
    }

    void Widget::setStretch(float stretch)
    {
        if(stretch == m_stretch)
            return;

        m_stretch = std::max(stretch, 0.0f);
        requestLayout();
    }

    void Widget::setFloating(bool floating)
    {
        if(floating == m_floating)
            return;

        m_floating = floating;
        requestLayout();
    }

    math::Vec2 Widget::getPreferredSize() const
    {
        math::Vec2 size = m_wantedSize;

        if(size.x > 0.0f && size.y > 0.0f)
            return size;

        if(!m_naturalSize)
            m_naturalSize = glm::ceil(measure());

        if(size.x <= 0.0f)
            size.x = m_naturalSize->x;

        if(size.y <= 0.0f)
            size.y = m_naturalSize->y;

        return size;
    }

    Widget* Widget::getParent() const
    {
        return m_parent;
    }

    const std::string& Widget::getTooltip() const
    {
        return m_tooltip;
    }

    platform::CursorShape Widget::getCursor() const
    {
        return m_cursor;
    }

    math::Vec2 Widget::getPosition() const
    {
        return m_position;
    }

    math::Vec2 Widget::getRootPosition() const
    {
        math::Vec2 position = m_position;

        for(const Widget* widget = this; widget->m_parent && !widget->isPopup(); widget = widget->m_parent)
            position += widget->m_parent->m_position;

        return position;
    }

    math::Vec2 Widget::getSize() const
    {
        return m_size;
    }

    bool Widget::isVisible() const
    {
        return m_visible;
    }

    bool Widget::isEnabled() const
    {
        for(const Widget* widget = this; widget; widget = widget->m_parent)
            if(!widget->m_enabled)
                return false;

        return true;
    }

    bool Widget::containsFocus() const
    {
        for(const Widget* widget = getFocused(); widget; widget = widget->m_parent)
            if(widget == this)
                return true;

        return false;
    }

    const Font* Widget::getFont() const
    {
        if(m_font)
            return m_font;

        return m_parent ? m_parent->getFont() : nullptr;
    }

    const Theme& Widget::getTheme() const
    {
        static const Theme s_default;

        if(m_theme)
            return *m_theme;

        return m_parent ? m_parent->getTheme() : s_default;
    }

    void Widget::place(Widget& child, math::Vec2 position, math::Vec2 size)
    {
        child.m_position = position;

        if(size == child.m_size)
            return;

        child.m_size = size;
        child.m_needsLayout = true;
    }

    void Widget::startTimer(std::chrono::milliseconds delay)
    {
        setTimer(*this, delay);
    }

    void Widget::stopTimer()
    {
        setTimer(*this, std::nullopt);
    }

    Modifiers Widget::getModifiers() const
    {
        return m_parent ? m_parent->getModifiers() : Modifiers{};
    }

    void Widget::stopDrag()
    {
        stopDragFrom(*this);
    }

    math::Vec2 Widget::measure() const
    {
        if(!m_layout)
            return {};

        const int main = m_layout->direction == Direction::Row ? 0 : 1;
        const int cross = 1 - main;
        const std::vector<Widget*> children = getLayoutChildren();

        math::Vec2 size(0.0f);

        if(!children.empty())
            size[main] = m_layout->gap * static_cast<float>(children.size() - 1);

        for(const Widget* child : children)
        {
            const math::Vec2 childSize = child->getPreferredSize();
            size[main] += childSize[main];
            size[cross] = std::max(size[cross], childSize[cross]);
        }

        return size + m_layout->padding * 2.0f;
    }

    void Widget::onLayout()
    {
        if(!m_layout)
            return;

        const std::vector<Widget*> children = getLayoutChildren();

        if(children.empty())
            return;

        const int main = m_layout->direction == Direction::Row ? 0 : 1;
        const int cross = 1 - main;
        const math::Vec2 inner = glm::max(m_size - m_layout->padding * 2.0f, math::Vec2(0.0f));

        std::vector<math::Vec2> sizes;
        sizes.reserve(children.size());

        float left = inner[main] - m_layout->gap * static_cast<float>(children.size() - 1);
        float totalStretch = 0.0f;

        for(const Widget* child : children)
        {
            sizes.push_back(child->getPreferredSize());

            if(child->m_stretch > 0.0f)
                totalStretch += child->m_stretch;
            else
                left -= sizes.back()[main];
        }

        left = std::max(left, 0.0f);

        float cursor = m_layout->padding[main];

        for(size_t i = 0; i < children.size(); ++i)
        {
            Widget& child = *children[i];
            math::Vec2 size = sizes[i];
            math::Vec2 position(0.0f);

            if(child.m_stretch > 0.0f)
                size[main] = left * child.m_stretch / totalStretch;

            if(m_layout->align == Align::Stretch && child.m_wantedSize[cross] <= 0.0f)
                size[cross] = inner[cross];

            const float space = inner[cross] - size[cross];

            position[main] = std::round(cursor);
            position[cross] = m_layout->padding[cross];

            if(m_layout->align == Align::Center)
                position[cross] += std::floor(space * 0.5f);
            else if(m_layout->align == Align::End)
                position[cross] += space;

            cursor += size[main] + m_layout->gap;
            size[main] = std::round(cursor - m_layout->gap) - position[main];

            place(child, position, size);
        }
    }

    const Widget* Widget::getFocused() const
    {
        return m_parent ? m_parent->getFocused() : nullptr;
    }

    void Widget::setFocused(Widget* widget)
    {
        if(m_parent)
            m_parent->setFocused(widget);
    }

    void Widget::setTimer(Widget& widget, std::optional<std::chrono::milliseconds> delay)
    {
        if(m_parent)
            m_parent->setTimer(widget, delay);
    }

    void Widget::reveal(Widget& widget)
    {
        if(m_parent)
            m_parent->reveal(widget);
    }

    void Widget::stopDragFrom(Widget& source)
    {
        if(m_parent)
            m_parent->stopDragFrom(source);
    }

    bool Widget::runAction(const Shortcut& shortcut, bool repeated)
    {
        bool found = false;

        for(const auto& action : m_actions)
        {
            if(!action->hasShortcut(shortcut))
                continue;

            found = true;

            if(!action->isEnabled())
                continue;

            if(!repeated || action->isAutoRepeat())
                action->trigger();

            break;
        }

        return found;
    }

    void Widget::addChild(std::unique_ptr<Widget> child)
    {
        child->m_parent = this;
        child->resetLayout();
        m_children.push_back(std::move(child));
        requestLayout();
    }

    void Widget::resetLayout()
    {
        m_naturalSize.reset();
        m_needsLayout = true;

        for(const auto& child : m_children)
            child->resetLayout();
    }

    std::vector<Widget*> Widget::getLayoutChildren() const
    {
        std::vector<Widget*> children;
        children.reserve(m_children.size());

        for(const auto& child : m_children)
            if(child->m_visible && !child->m_floating && !child->m_deleteLater)
                children.push_back(child.get());

        return children;
    }
} //namespace vlx::ui
