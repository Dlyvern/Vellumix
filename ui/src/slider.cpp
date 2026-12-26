#include "vellumix/ui/slider.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/key_event.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_thumbSize = 14.0f;
        constexpr float k_trackHeight = 4.0f;
        constexpr float k_keySteps = 100.0f;
    } //namespace

    Slider::Slider(float min, float max)
    {
        setRange(min, max);
    }

    void Slider::setRange(float min, float max)
    {
        if(!std::isfinite(min) || !std::isfinite(max))
            return;

        m_min = min;
        m_max = std::max(min, max);
        m_value = std::clamp(m_value, m_min, m_max);
        requestRedraw();
    }

    void Slider::setStep(float step)
    {
        m_step = std::max(step, 0.0f);
    }

    void Slider::setValue(float value)
    {
        if(!std::isfinite(value))
            return;

        value = std::clamp(value, m_min, m_max);

        if(value == m_value)
            return;

        m_value = value;
        requestRedraw();
    }

    float Slider::getMin() const
    {
        return m_min;
    }

    float Slider::getMax() const
    {
        return m_max;
    }

    float Slider::getStep() const
    {
        return m_step;
    }

    float Slider::getValue() const
    {
        return m_value;
    }

    math::Vec2 Slider::measure() const
    {
        return {200.0f, 24.0f};
    }

    void Slider::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();
        const float center = getThumbCenter();
        const math::Vec2 track(0.0f, (size.y - k_trackHeight) * 0.5f);
        const math::Vec2 thumb(center - k_thumbSize * 0.5f, (size.y - k_thumbSize) * 0.5f);
        const float radius = k_thumbSize * 0.5f;

        const Color filled = isEnabled() ? theme.accent : theme.borderHovered;
        Color border = theme.borderHovered;

        if(m_focused || m_dragging)
            border = theme.accent;
        else if(m_hovered)
            border = theme.textDim;

        canvas.drawRect(track, {size.x, k_trackHeight}, theme.border, k_trackHeight * 0.5f);
        canvas.drawRect(track, {center, k_trackHeight}, filled, k_trackHeight * 0.5f);
        canvas.drawRect(thumb, math::Vec2(k_thumbSize), m_dragging ? theme.framePressed : theme.frameHovered, radius);
        canvas.drawBorder(thumb, math::Vec2(k_thumbSize), border, 2.0f, radius);
    }

    void Slider::onMouseEnter()
    {
        m_hovered = true;
        requestRedraw();
    }

    void Slider::onMouseLeave()
    {
        m_hovered = false;
        requestRedraw();
    }

    void Slider::onMouseMove(math::Vec2 position)
    {
        const float length = getTrackLength();

        if(!m_dragging || length <= 0.0f)
            return;

        const float fraction = std::clamp((position.x - m_grab - k_thumbSize * 0.5f) / length, 0.0f, 1.0f);

        if(change(m_min + (m_max - m_min) * fraction))
            m_changed = true;
    }

    void Slider::onMousePress(math::Vec2 position)
    {
        const float offset = position.x - getThumbCenter();
        const bool onThumb = std::abs(offset) <= k_thumbSize * 0.5f;

        m_dragging = true;
        m_changed = false;
        m_grab = onThumb ? offset : 0.0f;
        requestRedraw();

        if(!onThumb)
            onMouseMove(position);
    }

    void Slider::onMouseRelease(bool inside)
    {
        m_dragging = false;
        requestRedraw();

        if(m_changed && onFinished)
            onFinished(m_value);
    }

    bool Slider::acceptsFocus() const
    {
        return true;
    }

    void Slider::onFocusGained()
    {
        m_focused = true;
        requestRedraw();
    }

    void Slider::onFocusLost()
    {
        m_focused = false;
        requestRedraw();
    }

    bool Slider::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        const float step = m_step > 0.0f ? m_step : (m_max - m_min) / k_keySteps;

        switch(event.key)
        {
            case Key::Left:
            case Key::Down:
                changeAndFinish(m_value - step);
                return true;

            case Key::Right:
            case Key::Up:
                changeAndFinish(m_value + step);
                return true;

            case Key::Home:
                changeAndFinish(m_min);
                return true;

            case Key::End:
                changeAndFinish(m_max);
                return true;

            default:
                return false;
        }
    }

    float Slider::snap(float value) const
    {
        if(m_step > 0.0f)
            value = m_min + std::round((value - m_min) / m_step) * m_step;

        return std::clamp(value, m_min, m_max);
    }

    float Slider::getTrackLength() const
    {
        return std::max(getSize().x - k_thumbSize, 0.0f);
    }

    float Slider::getThumbCenter() const
    {
        const float range = m_max - m_min;
        const float fraction = range > 0.0f ? (m_value - m_min) / range : 0.0f;
        return k_thumbSize * 0.5f + getTrackLength() * fraction;
    }

    bool Slider::change(float value)
    {
        value = snap(value);

        if(value == m_value)
            return false;

        setValue(value);

        if(onChanged)
            onChanged(m_value);

        return true;
    }

    void Slider::changeAndFinish(float value)
    {
        if(change(value) && onFinished)
            onFinished(m_value);
    }
} //namespace vlx::ui
