#ifndef VLX_UI_MODIFIERS_HPP
#define VLX_UI_MODIFIERS_HPP

namespace vlx::ui
{
    struct Modifiers
    {
        bool control{false};
        bool shift{false};
        bool alt{false};

        bool operator==(const Modifiers&) const = default;
    };
} //namespace vlx::ui

#endif //VLX_UI_MODIFIERS_HPP
