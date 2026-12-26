#ifndef VLX_UI_PANEL_HPP
#define VLX_UI_PANEL_HPP

#include "color.hpp"
#include "widget.hpp"

#include <optional>

namespace vlx::ui
{
    class Panel : public Widget
    {
    public:
        void setColor(Color color);
        void setBorderColor(Color color);
        void setRadius(float radius);

        Color getColor() const;
        Color getBorderColor() const;
        float getRadius() const;

    protected:
        void onDraw(Canvas& canvas) override;

    private:
        std::optional<Color> m_color;
        std::optional<Color> m_borderColor;
        std::optional<float> m_radius;
    };
} //namespace vlx::ui

#endif //VLX_UI_PANEL_HPP
