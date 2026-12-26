#include "vellumix/ui/shortcut.hpp"

#include "vellumix/platform/input.hpp"

namespace vlx::ui
{
    namespace
    {
        std::string getKeyName(platform::Key key)
        {
            using platform::Key;

            const auto getOffset = [key](Key first) { return static_cast<int>(key) - static_cast<int>(first); };

            if(key >= Key::A && key <= Key::Z)
                return std::string(1, static_cast<char>('A' + getOffset(Key::A)));

            if(key >= Key::Num0 && key <= Key::Num9)
                return std::to_string(getOffset(Key::Num0));

            if(key >= Key::F1 && key <= Key::F12)
                return "F" + std::to_string(getOffset(Key::F1) + 1);

            if(key >= Key::Numpad0 && key <= Key::Numpad9)
                return "Num " + std::to_string(getOffset(Key::Numpad0));

            switch(key)
            {
                case Key::Space: return "Space";
                case Key::Enter: return "Enter";
                case Key::Escape: return "Esc";
                case Key::Tab: return "Tab";
                case Key::Backspace: return "Backspace";
                case Key::Insert: return "Ins";
                case Key::Delete: return "Del";
                case Key::Home: return "Home";
                case Key::End: return "End";
                case Key::PageUp: return "PgUp";
                case Key::PageDown: return "PgDn";
                case Key::Left: return "Left";
                case Key::Right: return "Right";
                case Key::Up: return "Up";
                case Key::Down: return "Down";
                case Key::PrintScreen: return "PrtSc";
                case Key::Pause: return "Pause";
                case Key::Apostrophe: return "'";
                case Key::Comma: return ",";
                case Key::Minus: return "-";
                case Key::Period: return ".";
                case Key::Slash: return "/";
                case Key::Semicolon: return ";";
                case Key::Equal: return "=";
                case Key::LeftBracket: return "[";
                case Key::Backslash: return "\\";
                case Key::RightBracket: return "]";
                case Key::GraveAccent: return "`";
                case Key::NumpadDecimal: return "Num .";
                case Key::NumpadDivide: return "Num /";
                case Key::NumpadMultiply: return "Num *";
                case Key::NumpadSubtract: return "Num -";
                case Key::NumpadAdd: return "Num +";
                case Key::NumpadEnter: return "Num Enter";
                case Key::NumpadEqual: return "Num =";
                default: return {};
            }
        }
    } //namespace

    std::string Shortcut::getText() const
    {
        const std::string name = getKeyName(key);

        if(name.empty())
            return {};

        std::string text;

        if(modifiers.control)
            text += "Ctrl+";

        if(modifiers.alt)
            text += "Alt+";

        if(modifiers.shift)
            text += "Shift+";

        return text + name;
    }
} //namespace vlx::ui
