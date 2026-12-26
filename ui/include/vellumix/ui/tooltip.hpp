#ifndef VLX_UI_TOOLTIP_HPP
#define VLX_UI_TOOLTIP_HPP

#include "widget.hpp"

#include <string>

namespace vlx::ui
{
    class Tooltip : public Widget
    {
    public:
        void showNear(math::Vec2 point, math::Vec2 area, std::string text);

    protected:
        void onDraw(Canvas& canvas) override;

    private:
        std::string m_text;
    };
} //namespace vlx::ui

#endif //VLX_UI_TOOLTIP_HPP
