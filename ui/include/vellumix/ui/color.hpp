#ifndef VLX_UI_COLOR_HPP
#define VLX_UI_COLOR_HPP

#include <cstdint>

namespace vlx::ui
{
    struct Color
    {
        uint8_t r{255};
        uint8_t g{255};
        uint8_t b{255};
        uint8_t a{255};

        bool operator==(const Color&) const = default;

        static constexpr Color fromHex(uint32_t rgb)
        {
            return {uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb), 255};
        }
    };
} //namespace vlx::ui

#endif //VLX_UI_COLOR_HPP
