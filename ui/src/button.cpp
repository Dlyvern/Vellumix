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

    void Button::setStyle(ButtonStyle style)
    {
        if(style == m_style)
            return;

        m_style = style;
        requestRedraw();
    }

    void Button::setElide(Elide elide)
    {
        if(elide == m_elide)
            return;

        m_elide = elide;
        requestRedraw();
    }

    const std::string& Button::getText() const
    {
        return m_text;
    }

    IconFunction Button::getIcon() const
    {
        return m_icon;
    }

    ButtonStyle Button::getStyle() const
    {
        return m_style;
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
        const bool enabled = isEnabled();
        const bool accent = enabled && m_style == ButtonStyle::Accent;
        const bool danger = enabled && m_style == ButtonStyle::Danger;
        Color background = accent ? theme.accent : theme.frame;

        if(m_pressed)
            background = accent ? theme.accentPressed : theme.framePressed;
        else if(m_hovered)
            background = accent ? theme.accentHovered : theme.frameHovered;

        canvas.drawRect({}, getSize(), background, theme.radius);

        if(!accent)
            canvas.drawBorder({}, getSize(), danger ? theme.danger : theme.border, 1.0f, theme.radius);

        Color color = enabled ? theme.text : theme.textDim;

        if(accent)
            color = theme.accentText;
        else if(danger)
            color = theme.danger;

        if(m_icon && m_text.empty())
        {
            m_icon(canvas, getSize() * 0.5f, k_iconSize, color);
            return;
        }

        const Font* font = getFont();

        if(!font)
            return;

        const float iconSpace = m_icon ? k_iconSize + k_iconGap : 0.0f;
        const std::string text = shorten(*font, m_text, getSize().x - iconSpace - k_textMargin * 2.0f, m_elide);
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
