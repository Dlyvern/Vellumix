#ifndef VLX_UI_SEPARATOR_HPP
#define VLX_UI_SEPARATOR_HPP

#include "widget.hpp"

namespace vlx::ui
{
    class Separator : public Widget
    {
    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
    };
} //namespace vlx::ui

#endif //VLX_UI_SEPARATOR_HPP
