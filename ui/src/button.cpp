#include "vellumix/ui/button.hpp"

#include "shorten.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

namespace vlx::ui
{
    namespace
    {
        constexpr float k_height = 32.0f;
        constexpr float k_padding = 16.0f;
        constexpr float k_textMargin = 6.0f;
        constexpr float k_iconSize = 14.0f;
        constexpr float k_iconGap = 8.0f;
    } //namespace

    Button::Button(std::string text) : m_text(std::move(text))
    {

    }

    void Button::setText(std::string text)
    {
        if(text == m_text)
            return;

        m_text = std::move(text);
        requestLayout();
    }

    void Button::setIcon(IconFunction icon)
    {
        if(icon == m_icon)
            return;

        m_icon = icon;
        requestLayout();
    }

    const std::string& Button::getText() const
    {
        return m_text;
    }

    IconFunction Button::getIcon() const
    {
        return m_icon;
    }

    math::Vec2 Button::measure() const
    {
        const Font* font = getFont();

        if(m_text.empty())
            return math::Vec2(k_height);

        const float iconSpace = m_icon ? k_iconSize + k_iconGap : 0.0f;
        return {font ? font->measure(m_text).x + iconSpace + k_padding * 2.0f : 0.0f, k_height};
    }

    void Button::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        Color background = theme.frame;

        if(m_pressed)
            background = theme.framePressed;
        else if(m_hovered)
            background = theme.frameHovered;

        canvas.drawRect({}, getSize(), background, theme.radius);
        canvas.drawBorder({}, getSize(), theme.border, 1.0f, theme.radius);

        const Color color = isEnabled() ? theme.text : theme.textDim;

        if(m_icon && m_text.empty())
        {
            m_icon(canvas, getSize() * 0.5f, k_iconSize, color);
            return;
        }

        const Font* font = getFont();

        if(!font)
            return;

        const float iconSpace = m_icon ? k_iconSize + k_iconGap : 0.0f;
        const std::string text = shorten(*font, m_text, getSize().x - iconSpace - k_textMargin * 2.0f, Elide::End);
        const math::Vec2 textSize = font->measure(text);
        const float left = (getSize().x - textSize.x - iconSpace) * 0.5f;

        if(m_icon)
            m_icon(canvas, {left + k_iconSize * 0.5f, getSize().y * 0.5f}, k_iconSize, color);

        canvas.drawText(*font, {left + iconSpace, (getSize().y - textSize.y) * 0.5f}, text, color);
    }

    void Button::onMouseEnter()
    {
        m_hovered = true;
        requestRedraw();
    }

    void Button::onMouseLeave()
    {
        m_hovered = false;
        requestRedraw();
    }

    void Button::onMousePress(math::Vec2 position)
    {
        m_pressed = true;
        requestRedraw();
    }

    void Button::onMouseRelease(bool inside)
    {
        m_pressed = false;
        requestRedraw();

        if(inside && onClicked)
            onClicked();
    }
} //namespace vlx::ui
