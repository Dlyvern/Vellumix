#include "vellumix/ui/progress_bar.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_width = 200.0f;
        constexpr float k_height = 8.0f;
        constexpr float k_textHeight = 22.0f;
    } //namespace

    ProgressBar::ProgressBar(float value)
    {
        setValue(value);
    }

    void ProgressBar::setValue(float value)
    {
        if(!std::isfinite(value))
            return;

        value = std::clamp(value, 0.0f, 1.0f);

        if(value == m_value)
            return;

        m_value = value;
        requestRedraw();
    }

    void ProgressBar::setText(std::string text)
    {
        if(text == m_text)
            return;

        const bool changesHeight = text.empty() != m_text.empty();
        m_text = std::move(text);

        if(changesHeight)
            requestLayout();
        else
            requestRedraw();
    }

    void ProgressBar::setColor(Color color)
    {
        if(color == m_color)
            return;

        m_color = color;
        requestRedraw();
    }

    float ProgressBar::getValue() const
    {
        return m_value;
    }

    const std::string& ProgressBar::getText() const
    {
        return m_text;
    }

    Color ProgressBar::getColor() const
    {
        return m_color.value_or(getTheme().accent);
    }

    math::Vec2 ProgressBar::measure() const
    {
        return {k_width, m_text.empty() ? k_height : k_textHeight};
    }

    void ProgressBar::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();
        const float filled = size.x * m_value;
        const Font* font = getFont();

        const auto drawPart = [&](float left, float right, Color background, Color text)
        {
            if(right <= left)
                return;

            canvas.pushClip({left, 0.0f}, {right - left, size.y});
            canvas.drawRect({}, size, background, theme.fieldRadius);

            if(font && !m_text.empty())
                canvas.drawText(*font, (size - font->measure(m_text)) * 0.5f, m_text, text);

            canvas.popClip();
        };

        drawPart(filled, size.x, theme.border, isEnabled() ? theme.text : theme.textDim);
        drawPart(0.0f, filled, isEnabled() ? getColor() : theme.borderHovered, theme.frame);
    }
} //namespace vlx::ui
