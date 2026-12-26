#include "vellumix/ui/checkbox.hpp"

#include "icons.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"

#include <cmath>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_height = 24.0f;
        constexpr float k_boxSize = 18.0f;
        constexpr float k_gap = 8.0f;
    } //namespace

    Checkbox::Checkbox(std::string text) : m_text(std::move(text))
    {

    }

    void Checkbox::setText(std::string text)
    {
        if(text == m_text)
            return;

        m_text = std::move(text);
        requestLayout();
    }

    void Checkbox::setChecked(bool checked)
    {
        if(checked == m_checked)
            return;

        m_checked = checked;
        requestRedraw();
    }

    const std::string& Checkbox::getText() const
    {
        return m_text;
    }

    bool Checkbox::isChecked() const
    {
        return m_checked;
    }

    math::Vec2 Checkbox::measure() const
    {
        const Font* font = getFont();

        if(m_text.empty() || !font)
            return {k_boxSize, k_height};

        return {k_boxSize + k_gap + font->measure(m_text).x, k_height};
    }

    void Checkbox::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();
        const math::Vec2 box(0.0f, std::floor((size.y - k_boxSize) * 0.5f));

        Color background = m_hovered ? theme.frameHovered : theme.frame;
        Color border = m_hovered ? theme.borderHovered : theme.border;

        if(m_checked)
            background = isEnabled() ? theme.accent : theme.border;

        if(m_focused)
            border = m_checked ? theme.text : theme.accent;

        canvas.drawRect(box, math::Vec2(k_boxSize), background, theme.fieldRadius);

        if(!m_checked || m_focused)
            canvas.drawBorder(box, math::Vec2(k_boxSize), border, 1.0f, theme.fieldRadius);

        if(m_checked)
            drawTick(canvas, box + math::Vec2(k_boxSize * 0.5f), isEnabled() ? theme.frame : theme.textDim);

        if(const Font* font = getFont(); font && !m_text.empty())
        {
            const math::Vec2 position(k_boxSize + k_gap, (size.y - font->getLineHeight()) * 0.5f);
            canvas.drawText(*font, position, m_text, isEnabled() ? theme.text : theme.textDim);
        }
    }

    void Checkbox::onMouseEnter()
    {
        m_hovered = true;
        requestRedraw();
    }

    void Checkbox::onMouseLeave()
    {
        m_hovered = false;
        requestRedraw();
    }

    void Checkbox::onMouseRelease(bool inside)
    {
        if(inside)
            toggle();
    }

    bool Checkbox::acceptsFocus() const
    {
        return true;
    }

    void Checkbox::onFocusGained()
    {
        m_focused = true;
        requestRedraw();
    }

    void Checkbox::onFocusLost()
    {
        m_focused = false;
        requestRedraw();
    }

    bool Checkbox::onKeyPress(const KeyEvent& event)
    {
        if(event.key != platform::Key::Space)
            return false;

        if(!event.repeated)
            toggle();

        return true;
    }

    void Checkbox::toggle()
    {
        setChecked(!m_checked);

        if(onChanged)
            onChanged(m_checked);
    }
} //namespace vlx::ui
