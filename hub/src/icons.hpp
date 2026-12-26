#ifndef VLX_FOLIO_ICONS_HPP
#define VLX_FOLIO_ICONS_HPP

#include "vellumix/math/math.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/color.hpp"

namespace vlx::folio::icons
{
    void drawMore(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawCross(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawGear(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
} //namespace vlx::folio::icons

#endif //VLX_FOLIO_ICONS_HPP
