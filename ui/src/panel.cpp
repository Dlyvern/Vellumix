#include "vellumix/ui/panel.hpp"

#include "vellumix/ui/canvas.hpp"

namespace vlx::ui
{
    void Panel::setColor(Color color)
    {
        if(color == m_color)
            return;

        m_color = color;
        requestRedraw();
    }

    void Panel::setBorderColor(Color color)
    {
        if(color == m_borderColor)
            return;

        m_borderColor = color;
        requestRedraw();
    }

    void Panel::setRadius(float radius)
    {
        if(radius == m_radius)
            return;

        m_radius = radius;
        requestRedraw();
    }

    Color Panel::getColor() const
    {
        return m_color.value_or(getTheme().popup);
    }

    Color Panel::getBorderColor() const
    {
        return m_borderColor.value_or(getTheme().border);
    }

    float Panel::getRadius() const
    {
        return m_radius.value_or(getTheme().radius);
    }

    void Panel::onDraw(Canvas& canvas)
    {
        canvas.drawRect({}, getSize(), getColor(), getRadius());
        canvas.drawBorder({}, getSize(), getBorderColor(), 1.0f, getRadius());
    }
} //namespace vlx::ui
