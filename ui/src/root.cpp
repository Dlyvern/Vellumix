#include "vellumix/ui/root.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/dialog.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/popup.hpp"
#include "vellumix/ui/tooltip.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr std::chrono::milliseconds k_tooltipDelay{500};
        constexpr std::chrono::milliseconds k_doubleClickTime{400};
        constexpr float k_doubleClickDistance = 4.0f;

        constexpr std::chrono::milliseconds k_dragScrollDelay{16};
        constexpr float k_dragDistance = 4.0f;
        constexpr math::Vec2 k_dragOffset(14.0f, 6.0f);
        constexpr math::Vec2 k_dragPadding(8.0f, 4.0f);
        constexpr float k_dragIconSize = 14.0f;
        constexpr float k_dragIconGap = 6.0f;

        bool isFurther(math::Vec2 from, math::Vec2 to, float distance)
        {
            const math::Vec2 moved = glm::abs(to - from);
            return std::max(moved.x, moved.y) > distance;
        }
    } //namespace

    Root::Root() : m_tooltipWidget(std::make_unique<Tooltip>())
    {
        m_tooltipWidget->m_parent = this;
        m_tooltipWidget->m_visible = false;
    }

    Root::~Root() = default;

    void Root::handleInput(const platform::Input& input, float scale)
    {
        deleteMarked(*this);
        closeUnreachablePopups();
        updateLayout();

        if(m_focused && !isReachable(*m_focused))
            setFocused(nullptr);

        const math::Vec2 mouse = input.getMousePosition() / scale;
        const bool mouseMoved = mouse != m_mouse;
        m_mouse = mouse;
        m_modifiers = readModifiers(input);

        runTimers();
        updateLayout();

        Widget* target = findTarget(input);

        const bool scrolledByWheel = scrollAt(target, input.getScrollDelta());
        const bool scrolled = scrollForDrag(target) || scrolledByWheel;

        if(scrolled)
        {
            updateLayout();
            target = findTarget(input);
        }

        if(m_pressed && m_canStartDrag && isFurther(mouse, m_lastClickPosition, k_dragDistance))
            startDrag(*m_pressed);

        Widget* hovered = m_drag || m_middlePressed ? nullptr : target;
        const bool hoverChanged = hovered != m_hovered;
        setHovered(hovered);

        if(m_drag)
            dragOver(target);
        else if(m_middlePressed && mouseMoved)
            m_middlePressed->onMiddleMove(toLocal(*m_middlePressed, mouse));
        else if(mouseMoved || hoverChanged || scrolled)
            if(Widget* receiver = m_pressed ? m_pressed : m_hovered)
                receiver->onMouseMove(toLocal(*receiver, mouse));

        if(input.wasPressed(platform::MouseButton::Left) && !m_middlePressed)
        {
            const bool dismisses = !target && !m_popups.empty();
            const bool hitsHost = target && !m_popups.empty() && !findPopup(target);

            hideTooltip();

            if(!hitsHost)
                closePopupsAbove(target);

            if(!dismisses)
                focusAt(target);

            if(target)
                press(*target);
            else
                m_lastClicked = nullptr;
        }

        if(input.wasReleased(platform::MouseButton::Left) && m_drag)
            finishDrag(true);

        if(input.wasReleased(platform::MouseButton::Left) && m_pressed)
        {
            Widget* pressed = m_pressed;
            m_pressed = nullptr;
            pressed->onMouseRelease(pressed == target);
        }

        if(input.wasPressed(platform::MouseButton::Right) && !m_drag && !m_middlePressed)
        {
            hideTooltip();
            closePopupsAbove(target);
            target = findTarget(input);
            m_rightPressed = target;
        }

        if(input.wasReleased(platform::MouseButton::Right) && m_rightPressed)
        {
            if(m_rightPressed == target)
                rightClick(*target);

            m_rightPressed = nullptr;
        }

        if(input.wasPressed(platform::MouseButton::Middle) && !isHolding())
            pressMiddle(input);

        if(input.wasReleased(platform::MouseButton::Middle) && m_middlePressed)
            std::exchange(m_middlePressed, nullptr)->onMiddleRelease();

        if(!input.getTypedText().empty())
            findKeyReceiver().onText(input.getTypedText());

        handleKeys(input);
        deleteMarked(*this);

        if(!m_pressed)
            updateTooltip(mouseMoved);
    }

    void Root::draw(Canvas& canvas)
    {
        updateLayout();
        m_needsRedraw = false;
        canvas.clear();
        drawTree(*this, canvas, {});

        for(Popup* popup : m_popups)
            drawTree(*popup, canvas, {});

        drawTree(*m_tooltipWidget, canvas, {});

        if(m_drag)
            drawDrag(canvas);
    }

    void Root::closePopups()
    {
        closePopupsAbove(nullptr);
    }

    Dialog* Root::findOpenDialog()
    {
        return dynamic_cast<Dialog*>(findFocusTrap(*this));
    }

    void Root::requestRedraw()
    {
        m_needsRedraw = true;
    }

    void Root::requestLayout()
    {
        Widget::requestLayout();
        requestRedraw();
    }

    bool Root::needsRedraw() const
    {
        return m_needsRedraw;
    }

    double Root::getSecondsUntilUpdate() const
    {
        Clock::time_point next = m_tooltipTime.value_or(Clock::time_point::max());

        for(const Timer& timer : m_timers)
            next = std::min(next, timer.time);

        if(m_dragScrollTime)
            next = std::min(next, *m_dragScrollTime);

        if(next == Clock::time_point::max())
            return std::numeric_limits<double>::infinity();

        return std::max(std::chrono::duration<double>(next - Clock::now()).count(), 0.0);
    }

    platform::CursorShape Root::getCurrentCursor() const
    {
        if(m_pressed)
            return m_pressed->getCursor();

        return m_hovered ? m_hovered->getCursor() : platform::CursorShape::Arrow;
    }

    Modifiers Root::getModifiers() const
    {
        return m_modifiers;
    }

    Modifiers Root::readModifiers(const platform::Input& input)
    {
        using platform::Key;

        Modifiers modifiers;
        modifiers.alt = input.isDown(Key::LeftAlt) || input.isDown(Key::RightAlt);
        modifiers.control = !modifiers.alt && (input.isDown(Key::LeftControl) || input.isDown(Key::RightControl));
        modifiers.shift = input.isDown(Key::LeftShift) || input.isDown(Key::RightShift);
        return modifiers;
    }

    const Widget* Root::findPopup(const Widget* widget)
    {
        while(widget && !widget->isPopup())
            widget = widget->m_parent;

        return widget;
    }

    void Root::openPopup(Popup& popup)
    {
        closePopup(popup);
        closePopupsAbove(popup.getParent());
        hideTooltip();
        m_popups.push_back(&popup);
        popup.setVisible(true);
    }

    void Root::closePopup(Popup& popup)
    {
        while(std::ranges::find(m_popups, &popup) != m_popups.end())
            closeTopPopup();
    }

    void Root::closePopupsAbove(const Widget* widget)
    {
        const Widget* popup = findPopup(widget);

        while(!m_popups.empty() && m_popups.back() != popup)
            closeTopPopup();
    }

    void Root::closeTopPopup()
    {
        Popup* popup = m_popups.back();
        m_popups.pop_back();
        popup->setVisible(false);
        hideTooltip();

        if(popup->onClosed)
            popup->onClosed();
    }

    void Root::closeUnreachablePopups()
    {
        const auto isHidden = [](const Popup* popup) { return !isReachable(*popup); };

        while(std::ranges::any_of(m_popups, isHidden))
            closeTopPopup();
    }

    Widget* Root::findTarget(const platform::Input& input)
    {
        if(!input.isMouseInside())
            return nullptr;

        for(auto popup = m_popups.rbegin(); popup != m_popups.rend(); ++popup)
            if(Widget* found = findAt(**popup, m_mouse))
                return found;

        if(m_popups.empty())
            return findAt(*this, m_mouse);

        Widget* host = findPopupHost();
        return host ? findAt(*host, toLocal(*host, m_mouse) + host->m_position) : nullptr;
    }

    Widget* Root::findPopupHost() const
    {
        Widget* widget = m_popups.empty() ? nullptr : m_popups.front()->m_parent;

        while(widget && !widget->hostsPopups())
            widget = widget->m_parent;

        return widget;
    }

    Widget& Root::findKeyReceiver()
    {
        Widget* focused = m_focused && isReachable(*m_focused) ? m_focused : nullptr;

        if(!m_popups.empty() && (!focused || findPopup(focused) != m_popups.back()))
            return *m_popups.back();

        if(focused)
            return *focused;

        Widget* trap = findFocusTrap(*this);
        return trap ? *trap : *this;
    }

    Widget* Root::findAt(Widget& widget, math::Vec2 point)
    {
        if(!widget.m_visible || !widget.m_enabled || widget.m_ignoresMouse || widget.m_deleteLater)
            return nullptr;

        const math::Vec2 local = point - widget.m_position;
        const bool inside = local.x >= 0.0f && local.y >= 0.0f && local.x < widget.m_size.x && local.y < widget.m_size.y;

        if(!inside && widget.clipsChildren())
            return nullptr;

        for(auto child = widget.m_children.rbegin(); child != widget.m_children.rend(); ++child)
        {
            if((*child)->isPopup())
                continue;

            if(Widget* found = findAt(**child, local))
                return found;
        }

        return inside ? &widget : nullptr;
    }

    Widget* Root::findFocusTrap(Widget& widget)
    {
        if(!widget.m_visible || !widget.m_enabled || widget.m_deleteLater)
            return nullptr;

        for(auto child = widget.m_children.rbegin(); child != widget.m_children.rend(); ++child)
            if(!(*child)->isPopup())
                if(Widget* found = findFocusTrap(**child))
                    return found;

        return widget.trapsFocus() ? &widget : nullptr;
    }

    math::Vec2 Root::toLocal(const Widget& widget, math::Vec2 point)
    {
        return point - widget.getRootPosition();
    }

    bool Root::isReachable(const Widget& widget)
    {
        for(const Widget* current = &widget; current; current = current->m_parent)
            if(!current->m_visible || !current->m_enabled || current->m_deleteLater)
                return false;

        return true;
    }

    void Root::updateLayout()
    {
        if(!m_needsLayout)
            return;

        layoutTree(*this);

        for(Popup* popup : m_popups)
        {
            popup->arrange(getSize());
            layoutTree(*popup);
        }
    }

    void Root::runTimers()
    {
        const Clock::time_point now = Clock::now();
        const auto isDue = [now](const Timer& timer) { return timer.time <= now; };

        for(auto timer = std::ranges::find_if(m_timers, isDue); timer != m_timers.end(); timer = std::ranges::find_if(m_timers, isDue))
        {
            Widget* widget = timer->widget;
            m_timers.erase(timer);
            widget->onTimer();
        }
    }

    bool Root::scrollAt(Widget* target, float delta)
    {
        if(delta == 0.0f)
            return false;

        for(Widget* widget = target; widget; widget = widget->m_parent)
            if(widget->onScroll(toLocal(*widget, m_mouse), delta))
                return true;

        return false;
    }

    void Root::focusAt(Widget* target)
    {
        Widget* focus = target;

        while(focus && !focus->acceptsFocus())
        {
            if(focus->keepsFocus())
                return;

            focus = focus->isPopup() ? nullptr : focus->m_parent;
        }

        const Widget* popup = findPopup(target);

        if(focus || !popup || findPopup(m_focused) == popup)
            setFocused(focus);
    }

    void Root::press(Widget& target)
    {
        const Clock::time_point now = Clock::now();
        const bool samePlace = !isFurther(m_mouse, m_lastClickPosition, k_doubleClickDistance);
        const bool isDouble = &target == m_lastClicked && samePlace && now - m_lastClickTime <= k_doubleClickTime;

        m_pressed = &target;
        m_canStartDrag = true;
        m_lastClicked = isDouble ? nullptr : &target;
        m_lastClickTime = now;
        m_lastClickPosition = m_mouse;

        const math::Vec2 position = toLocal(target, m_mouse);
        target.onMousePress(position);

        if(isDouble)
            target.onDoubleClick(position);
    }

    void Root::rightClick(Widget& target)
    {
        for(Widget* widget = &target; widget; widget = widget->m_parent)
            if(widget->onRightClick(toLocal(*widget, m_mouse)))
                return;
    }

    void Root::pressMiddle(const platform::Input& input)
    {
        hideTooltip();
        closePopupsAbove(findTarget(input));

        Widget* widget = findTarget(input);

        while(widget && !widget->onMiddlePress(toLocal(*widget, m_mouse)))
            widget = widget->isPopup() ? nullptr : widget->m_parent;

        m_middlePressed = widget;
    }

    bool Root::isHolding() const
    {
        return m_pressed || m_rightPressed || m_middlePressed || m_drag;
    }

    void Root::collectFocusable(Widget& widget, std::vector<Widget*>& result)
    {
        if(!widget.m_visible || !widget.m_enabled || widget.m_deleteLater)
            return;

        if(widget.trapsFocus())
            result.clear();
        else if(widget.acceptsTabFocus())
            result.push_back(&widget);

        for(const auto& child : widget.m_children)
            if(!child->isPopup())
                collectFocusable(*child, result);
    }

    void Root::moveFocus(bool backwards)
    {
        std::vector<Widget*> widgets;
        collectFocusable(m_popups.empty() ? static_cast<Widget&>(*this) : *m_popups.back(), widgets);

        if(widgets.empty())
            return;

        const auto current = std::ranges::find(widgets, m_focused);
        size_t index = backwards ? widgets.size() - 1 : 0;

        if(current != widgets.end())
            index = (static_cast<size_t>(current - widgets.begin()) + (backwards ? widgets.size() - 1 : 1)) % widgets.size();

        hideTooltip();
        setFocused(widgets[index]);
        reveal(*widgets[index]);
    }

    void Root::reveal(Widget& widget)
    {
        updateLayout();

        math::Vec2 position(0.0f);

        for(Widget* current = &widget; current->m_parent && !current->isPopup(); current = current->m_parent)
        {
            position += current->m_position;
            current->m_parent->onReveal(position, widget.m_size);
        }
    }

    void Root::layoutTree(Widget& widget)
    {
        if(!widget.m_needsLayout || !widget.m_visible || widget.m_deleteLater)
            return;

        widget.m_needsLayout = false;
        widget.onLayout();

        for(const auto& child : widget.m_children)
        {
            if(child->isPopup())
                continue;

            child->m_needsLayout |= child->m_floating;
            layoutTree(*child);
        }
    }

    void Root::drawTree(Widget& widget, Canvas& canvas, math::Vec2 origin)
    {
        if(!widget.m_visible || widget.m_deleteLater)
            return;

        origin += widget.m_position;
        canvas.setOrigin(origin);

        const bool clips = widget.clipsChildren();

        if(canvas.isVisible({}, widget.m_size))
            widget.onDraw(canvas);
        else if(clips)
            return;

        if(clips)
            canvas.pushClip({}, widget.m_size);

        for(const auto& child : widget.m_children)
            if(!child->isPopup())
                drawTree(*child, canvas, origin);

        if(clips)
            canvas.popClip();
    }

    const Widget* Root::getFocused() const
    {
        return m_focused;
    }

    void Root::setFocused(Widget* widget)
    {
        if(widget == m_focused)
            return;

        Widget* previous = std::exchange(m_focused, widget);
        requestRedraw();

        if(previous)
            previous->onFocusLost();

        if(widget && m_focused == widget)
            widget->onFocusGained();
    }

    void Root::setTimer(Widget& widget, std::optional<std::chrono::milliseconds> delay)
    {
        std::erase_if(m_timers, [&widget](const Timer& timer) { return timer.widget == &widget; });

        if(delay)
            m_timers.push_back({&widget, Clock::now() + *delay});
    }

    void Root::stopDragFrom(Widget& source)
    {
        if(m_dragSource == &source)
            finishDrag(false);
    }

    void Root::startDrag(Widget& source)
    {
        m_canStartDrag = false;

        std::optional<DragData> data = source.onDragStart(toLocal(source, m_lastClickPosition));

        if(!data)
            return;

        hideTooltip();
        m_drag = std::make_shared<const DragData>(std::move(*data));
        m_dragSource = &source;
        m_pressed = nullptr;
        m_lastClicked = nullptr;
        source.onMouseRelease(false);
    }

    void Root::dragOver(Widget* target)
    {
        const std::shared_ptr<const DragData> data = m_drag;
        Widget* found = target;

        while(found && !found->onDragOver(*data, toLocal(*found, m_mouse)))
            found = found->isPopup() ? nullptr : found->m_parent;

        requestRedraw();

        if(!m_drag || found == m_dropTarget)
            return;

        if(Widget* previous = std::exchange(m_dropTarget, found))
            previous->onDragLeave();
    }

    bool Root::scrollForDrag(Widget* target)
    {
        const Clock::time_point now = Clock::now();

        if(!m_drag || (m_dragScrollTime && now < *m_dragScrollTime))
            return false;

        m_dragScrollTime.reset();

        for(Widget* widget = target; widget; widget = widget->isPopup() ? nullptr : widget->m_parent)
        {
            if(!widget->onDragScroll(toLocal(*widget, m_mouse)))
                continue;

            m_dragScrollTime = now + k_dragScrollDelay;
            return true;
        }

        return false;
    }

    void Root::finishDrag(bool drops)
    {
        const std::shared_ptr<const DragData> data = std::exchange(m_drag, nullptr);
        Widget* source = std::exchange(m_dragSource, nullptr);
        Widget* target = std::exchange(m_dropTarget, nullptr);

        m_dragScrollTime.reset();
        requestRedraw();

        if(target)
            target->onDragLeave();

        const bool dropped = drops && target;

        if(dropped)
            target->onDrop(*data, toLocal(*target, m_mouse));

        if(source)
            source->onDragEnd(dropped);
    }

    void Root::drawDrag(Canvas& canvas) const
    {
        const Font* font = getFont();

        if(!font)
            return;

        const Theme& theme = getTheme();
        const float iconSpace = m_drag->icon ? k_dragIconSize + k_dragIconGap : 0.0f;
        const math::Vec2 size = glm::ceil(font->measure(m_drag->text) + k_dragPadding * 2.0f + math::Vec2(iconSpace, 0.0f));
        const math::Vec2 position = glm::round(glm::max(glm::min(m_mouse + k_dragOffset, getSize() - size), math::Vec2(0.0f)));

        canvas.setOrigin(position);
        canvas.drawRect({}, size, theme.popup, theme.radius);
        canvas.drawBorder({}, size, m_dropTarget ? theme.accent : theme.popupBorder, 1.0f, theme.radius);

        if(m_drag->icon)
            m_drag->icon(canvas, {k_dragPadding.x + k_dragIconSize * 0.5f, size.y * 0.5f}, k_dragIconSize, theme.textDim);

        canvas.drawText(*font, k_dragPadding + math::Vec2(iconSpace, 0.0f), m_drag->text, m_dropTarget ? theme.text : theme.textDim);
    }

    void Root::setHovered(Widget* widget)
    {
        if(widget == m_hovered)
            return;

        if(m_hovered)
            m_hovered->onMouseLeave();

        m_hovered = widget;

        if(m_hovered)
            m_hovered->onMouseEnter();
    }

    void Root::handleKeys(const platform::Input& input)
    {
        using platform::Key;

        KeyEvent event;
        event.control = m_modifiers.control;
        event.shift = m_modifiers.shift;

        for(uint16_t i = 1; i < static_cast<uint16_t>(Key::Count); ++i)
        {
            event.key = static_cast<Key>(i);
            const bool pressed = input.wasPressed(event.key);
            event.repeated = !pressed;

            if(!pressed && !input.wasRepeated(event.key))
                continue;

            if(m_drag && event.key == Key::Escape)
            {
                finishDrag(false);
                continue;
            }

            if(!sendKey(event) && event.key == Key::Tab && !event.control && !m_modifiers.alt)
                moveFocus(event.shift);
        }
    }

    bool Root::sendKey(const KeyEvent& event)
    {
        const bool canAct = !isHolding();
        const Shortcut shortcut{event.key, m_modifiers};

        for(Widget* widget = &findKeyReceiver(); widget; widget = widget->m_parent)
        {
            if(canAct && widget->runAction(shortcut, event.repeated))
                return true;

            if(widget->onKeyPress(event))
                return true;

            if(widget->isPopup() || widget->trapsFocus())
                return false;
        }

        return false;
    }

    void Root::updateTooltip(bool mouseMoved)
    {
        Widget* owner = m_hovered;

        while(owner && owner->m_tooltip.empty())
            owner = owner->isPopup() ? nullptr : owner->m_parent;

        if(owner != m_tooltipOwner || (owner && owner->m_tooltip != m_tooltipText))
        {
            hideTooltip();
            m_tooltipOwner = owner;
            m_tooltipText = owner ? owner->m_tooltip : std::string();

            if(owner)
                m_tooltipTime = Clock::now() + k_tooltipDelay;
        }
        else if(mouseMoved && m_tooltipTime)
        {
            m_tooltipTime = Clock::now() + k_tooltipDelay;
        }

        if(m_tooltipTime && Clock::now() >= *m_tooltipTime)
        {
            m_tooltipTime.reset();
            m_tooltipWidget->showNear(m_mouse, getSize(), m_tooltipText);
        }
    }

    void Root::hideTooltip()
    {
        m_tooltipTime.reset();
        m_tooltipWidget->setVisible(false);
    }

    void Root::forget(const Widget& widget)
    {
        if(m_hovered == &widget)
            m_hovered = nullptr;

        if(m_pressed == &widget)
            m_pressed = nullptr;

        if(m_rightPressed == &widget)
            m_rightPressed = nullptr;

        if(m_middlePressed == &widget)
            m_middlePressed = nullptr;

        if(m_lastClicked == &widget)
            m_lastClicked = nullptr;

        if(m_focused == &widget)
            m_focused = nullptr;

        if(m_dragSource == &widget)
            m_dragSource = nullptr;

        if(m_dropTarget == &widget)
            m_dropTarget = nullptr;

        if(m_tooltipOwner == &widget)
        {
            m_tooltipOwner = nullptr;
            hideTooltip();
        }

        std::erase(m_popups, &widget);
        std::erase_if(m_timers, [&widget](const Timer& timer) { return timer.widget == &widget; });

        for(const auto& child : widget.m_children)
            forget(*child);
    }

    void Root::deleteMarked(Widget& widget)
    {
        std::erase_if(widget.m_children, [this](const std::unique_ptr<Widget>& child)
        {
            if(!child->m_deleteLater)
                return false;

            forget(*child);
            return true;
        });

        for(const auto& child : widget.m_children)
            deleteMarked(*child);
    }
} //namespace vlx::ui
