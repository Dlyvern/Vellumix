#ifndef VLX_UI_KEY_EVENT_HPP
#define VLX_UI_KEY_EVENT_HPP

#include "vellumix/platform/input.hpp"

namespace vlx::ui
{
    struct KeyEvent
    {
        platform::Key key{platform::Key::Unknown};
        bool control{false};
        bool shift{false};
        bool repeated{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_KEY_EVENT_HPP
