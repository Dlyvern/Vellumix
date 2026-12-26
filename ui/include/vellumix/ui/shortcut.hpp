#ifndef VLX_UI_SHORTCUT_HPP
#define VLX_UI_SHORTCUT_HPP

#include "modifiers.hpp"

#include <cstdint>
#include <string>

namespace vlx::platform
{
    enum class Key : uint16_t;
}

namespace vlx::ui
{
    struct Shortcut
    {
        platform::Key key{};
        Modifiers modifiers;

        std::string getText() const;

        bool operator==(const Shortcut&) const = default;
    };
} //namespace vlx::ui

#endif //VLX_UI_SHORTCUT_HPP
