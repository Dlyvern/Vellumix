#include "vellumix/ui/combo_box.hpp"

#include "icons.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/menu.hpp"

#include <algorithm>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_padding = 10.0f;
        constexpr float k_arrowSpace = 28.0f;
        constexpr float k_minWidth = 120.0f;
        constexpr float k_height = 32.0f;
        constexpr float k_maxListHeight = 300.0f;
    } //namespace

    void ComboBox::addItem(std::string text)
    {
        m_items.push_back(std::move(text));
        requestLayout();
    }

    void ComboBox::setItems(std::vector<std::string> items)
    {
        if(items == m_items)
            return;

        if(m_menu)
            m_menu->close();

        m_items = std::move(items);

        if(m_selected >= m_items.size())
            m_selected = 0;

        requestLayout();
    }

    void ComboBox::setSelected(size_t index)
    {
        if(index >= m_items.size() || index == m_selected)
            return;

        m_selected = index;
        requestRedraw();
    }

    size_t ComboBox::getSelected() const
    {
        return m_selected;
    }

    const std::string& ComboBox::getSelectedText() const
    {
        static const std::string s_empty;
        return m_selected < m_items.size() ? m_items[m_selected] : s_empty;
    }

    size_t ComboBox::getItemCount() const
    {
        return m_items.size();
    }

    bool ComboBox::isOpen() const
    {
        return m_menu != nullptr;
    }

    math::Vec2 ComboBox::measure() const
    {
        float width = 0.0f;

        if(const Font* font = getFont())
            for(const std::string& item : m_items)
                width = std::max(width, font->measure(item).x);

        return {std::max(width + k_padding * 2.0f + k_arrowSpace, k_minWidth), k_height};
    }

    void ComboBox::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();

        Color border = theme.border;

        if(m_focused || m_menu)
            border = theme.accent;
        else if(m_hovered)
            border = theme.borderHovered;

        canvas.drawRect({}, size, m_hovered || m_menu ? theme.frameHovered : theme.frame, theme.fieldRadius);
        canvas.drawBorder({}, size, border, 1.0f, theme.fieldRadius);
        drawArrowDown(canvas, {size.x - k_arrowSpace * 0.5f, size.y * 0.5f}, isEnabled() ? theme.text : theme.textDim);

        if(const Font* font = getFont())
        {
            const math::Vec2 position(k_padding, (size.y - font->getLineHeight()) * 0.5f);

            canvas.pushClip({k_padding, 0.0f}, {size.x - k_padding - k_arrowSpace, size.y});
            canvas.drawText(*font, position, getSelectedText(), isEnabled() ? theme.text : theme.textDim);
            canvas.popClip();
        }
    }

    void ComboBox::onMouseEnter()
    {
        m_hovered = true;
        requestRedraw();
    }

    void ComboBox::onMouseLeave()
    {
        m_hovered = false;
        requestRedraw();
    }

    void ComboBox::onMousePress(math::Vec2 position)
    {
        open();
    }

    bool ComboBox::acceptsFocus() const
    {
        return true;
    }

    void ComboBox::onFocusGained()
    {
        m_focused = true;
        requestRedraw();
    }

    void ComboBox::onFocusLost()
    {
        m_focused = false;
        requestRedraw();
    }

    bool ComboBox::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        switch(event.key)
        {
            case Key::Up:
                if(m_selected > 0)
                    choose(m_selected - 1);

                return true;

            case Key::Down:
                choose(m_selected + 1);
                return true;

            case Key::Enter:
            case Key::NumpadEnter:
            case Key::Space:
                if(!event.repeated)
                    open();

                return true;

            default:
                return false;
        }
    }

    void ComboBox::open()
    {
        if(m_menu || m_items.empty())
            return;

        m_menu = &add<Menu>();
        m_menu->setMinWidth(getSize().x);
        m_menu->setMaxHeight(k_maxListHeight);

        MenuItem* selected = nullptr;

        for(size_t i = 0; i < m_items.size(); ++i)
        {
            MenuItem& item = m_menu->addItem(m_items[i]);
            item.onClicked = [this, i] { choose(i); };

            if(i == m_selected)
                selected = &item;
        }

        m_menu->onClosed = [this]
        {
            m_menu->deleteLater();
            m_menu = nullptr;
            requestRedraw();
        };

        m_menu->openBelow();

        if(selected)
        {
            selected->setChecked(true);
            m_menu->setCurrent(*selected);
        }
    }

    void ComboBox::choose(size_t index)
    {
        if(index >= m_items.size() || index == m_selected)
            return;

        setSelected(index);

        if(onSelected)
            onSelected(m_selected);
    }
} //namespace vlx::ui
