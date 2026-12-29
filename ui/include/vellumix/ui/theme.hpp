#ifndef VLX_UI_THEME_HPP
#define VLX_UI_THEME_HPP

#include "color.hpp"

namespace vlx::ui
{
    struct Theme
    {
        Color text{Color::fromHex(0xdadde2)};
        Color textDim{Color::fromHex(0x8d959f)};
        Color accent{Color::fromHex(0xdcc89e)};
        Color accentHovered{Color::fromHex(0xe8d8b6)};
        Color accentPressed{Color::fromHex(0xc2af87)};
        Color accentText{Color::fromHex(0x1a1814)};
        Color warning{Color::fromHex(0xe0a458)};
        Color danger{Color::fromHex(0xc4483c)};

        Color frame{Color::fromHex(0x2a2e33)};
        Color frameHovered{Color::fromHex(0x353a40)};
        Color framePressed{Color::fromHex(0x5f5c53)};

        Color border{Color::fromHex(0x363b42)};
        Color borderHovered{Color::fromHex(0x5f5c53)};

        Color background{Color::fromHex(0x1e2126)};
        Color popup{Color::fromHex(0x24282c)};
        Color popupBorder{Color::fromHex(0x4a4a46)};
        Color shade{0, 0, 0, 153};

        float radius{4.0f};
        float fieldRadius{3.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_THEME_HPP
