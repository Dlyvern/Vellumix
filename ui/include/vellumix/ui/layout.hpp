#ifndef VLX_UI_LAYOUT_HPP
#define VLX_UI_LAYOUT_HPP

#include "vellumix/math/math.hpp"

namespace vlx::ui
{
    enum class Direction
    {
        Row,
        Column
    };

    enum class Align
    {
        Start,
        Center,
        End,
        Stretch
    };

    struct Layout
    {
        Direction direction{Direction::Row};
        float gap{0.0f};
        math::Vec2 padding{0.0f};
        Align align{Align::Stretch};
    };
} //namespace vlx::ui

#endif //VLX_UI_LAYOUT_HPP
