#include "vellumix/ui/label.hpp"

#include "shorten.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <utility>

namespace vlx::ui
{
    Label::Label(std::string text) : m_text(std::move(text))
    {

    }

    void Label::setText(std::string text)
    {
        if(text == m_text)
            return;

        m_text = std::move(text);
        requestLayout();
    }

    const std::string& Label::getText() const
    {
        return m_text;
    }

    void Label::setStyle(TextStyle style)
    {
        if(style == m_style && !m_color)
            return;

        m_style = style;
        m_color.reset();
        requestRedraw();
    }

    TextStyle Label::getStyle() const
    {
        return m_style;
    }

    void Label::setColor(Color color)
    {
        if(color == m_color)
            return;

        m_color = color;
        requestRedraw();
    }

    Color Label::getColor() const
    {
        if(m_color)
            return *m_color;

        const Theme& theme = getTheme();

        switch(m_style)
        {
            case TextStyle::Dim: return theme.textDim;
            case TextStyle::Accent: return theme.accent;
            case TextStyle::Warning: return theme.warning;
            default: return theme.text;
        }
    }

    void Label::setElide(Elide elide)
    {
        if(elide == m_elide)
            return;

        m_elide = elide;
        requestRedraw();
    }

    Elide Label::getElide() const
    {
        return m_elide;
    }

    math::Vec2 Label::measure() const
    {
        const Font* font = getFont();
        return font ? font->measure(m_text) : math::Vec2(0.0f);
    }

    void Label::onDraw(Canvas& canvas)
    {
        const Font* font = getFont();

        if(!font)
            return;

        const math::Vec2 position(0.0f, std::max((getSize().y - font->measure(m_text).y) * 0.5f, 0.0f));
        const Color color = isEnabled() ? getColor() : getTheme().textDim;

        if(m_elide == Elide::None)
            canvas.drawText(*font, position, m_text, color);
        else
            canvas.drawText(*font, position, shorten(*font, m_text, getSize().x, m_elide), color);
    }
} //namespace vlx::ui
