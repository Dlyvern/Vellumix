#include "vellumix/ui/separator.hpp"

#include "vellumix/ui/canvas.hpp"

namespace vlx::ui
{
    math::Vec2 Separator::measure() const
    {
        return {1.0f, 1.0f};
    }

    void Separator::onDraw(Canvas& canvas)
    {
        canvas.drawRect({}, getSize(), getTheme().border);
    }
} //namespace vlx::ui
