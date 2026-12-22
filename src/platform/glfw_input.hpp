#ifndef VLX_PLATFORM_GLFW_INPUT_HPP
#define VLX_PLATFORM_GLFW_INPUT_HPP

#include "vellumix/platform/input.hpp"

#include "GLFW/glfw3.h"

namespace vlx::platform
{
    inline Key offsetKey(Key first, int offset)
    {
        return static_cast<Key>(static_cast<int>(first) + offset);
    }

    inline Key fromGlfwKey(int key)
    {
        if(key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
            return offsetKey(Key::A, key - GLFW_KEY_A);

        if(key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
            return offsetKey(Key::Num0, key - GLFW_KEY_0);

        if(key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12)
            return offsetKey(Key::F1, key - GLFW_KEY_F1);

        if(key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9)
            return offsetKey(Key::Numpad0, key - GLFW_KEY_KP_0);

        switch(key)
        {
            case GLFW_KEY_SPACE: return Key::Space;
            case GLFW_KEY_ENTER: return Key::Enter;
            case GLFW_KEY_ESCAPE: return Key::Escape;
            case GLFW_KEY_TAB: return Key::Tab;
            case GLFW_KEY_BACKSPACE: return Key::Backspace;
            case GLFW_KEY_INSERT: return Key::Insert;
            case GLFW_KEY_DELETE: return Key::Delete;
            case GLFW_KEY_HOME: return Key::Home;
            case GLFW_KEY_END: return Key::End;
            case GLFW_KEY_PAGE_UP: return Key::PageUp;
            case GLFW_KEY_PAGE_DOWN: return Key::PageDown;

            case GLFW_KEY_LEFT: return Key::Left;
            case GLFW_KEY_RIGHT: return Key::Right;
            case GLFW_KEY_UP: return Key::Up;
            case GLFW_KEY_DOWN: return Key::Down;

            case GLFW_KEY_LEFT_SHIFT: return Key::LeftShift;
            case GLFW_KEY_RIGHT_SHIFT: return Key::RightShift;
            case GLFW_KEY_LEFT_CONTROL: return Key::LeftControl;
            case GLFW_KEY_RIGHT_CONTROL: return Key::RightControl;
            case GLFW_KEY_LEFT_ALT: return Key::LeftAlt;
            case GLFW_KEY_RIGHT_ALT: return Key::RightAlt;
            case GLFW_KEY_LEFT_SUPER: return Key::LeftSuper;
            case GLFW_KEY_RIGHT_SUPER: return Key::RightSuper;
            case GLFW_KEY_MENU: return Key::Menu;

            case GLFW_KEY_CAPS_LOCK: return Key::CapsLock;
            case GLFW_KEY_SCROLL_LOCK: return Key::ScrollLock;
            case GLFW_KEY_NUM_LOCK: return Key::NumLock;
            case GLFW_KEY_PRINT_SCREEN: return Key::PrintScreen;
            case GLFW_KEY_PAUSE: return Key::Pause;

            case GLFW_KEY_APOSTROPHE: return Key::Apostrophe;
            case GLFW_KEY_COMMA: return Key::Comma;
            case GLFW_KEY_MINUS: return Key::Minus;
            case GLFW_KEY_PERIOD: return Key::Period;
            case GLFW_KEY_SLASH: return Key::Slash;
            case GLFW_KEY_SEMICOLON: return Key::Semicolon;
            case GLFW_KEY_EQUAL: return Key::Equal;
            case GLFW_KEY_LEFT_BRACKET: return Key::LeftBracket;
            case GLFW_KEY_BACKSLASH: return Key::Backslash;
            case GLFW_KEY_RIGHT_BRACKET: return Key::RightBracket;
            case GLFW_KEY_GRAVE_ACCENT: return Key::GraveAccent;

            case GLFW_KEY_KP_DECIMAL: return Key::NumpadDecimal;
            case GLFW_KEY_KP_DIVIDE: return Key::NumpadDivide;
            case GLFW_KEY_KP_MULTIPLY: return Key::NumpadMultiply;
            case GLFW_KEY_KP_SUBTRACT: return Key::NumpadSubtract;
            case GLFW_KEY_KP_ADD: return Key::NumpadAdd;
            case GLFW_KEY_KP_ENTER: return Key::NumpadEnter;
            case GLFW_KEY_KP_EQUAL: return Key::NumpadEqual;

            default: return Key::Unknown;
        }
    }

    inline MouseButton fromGlfwMouseButton(int button)
    {
        switch(button)
        {
            case GLFW_MOUSE_BUTTON_LEFT: return MouseButton::Left;
            case GLFW_MOUSE_BUTTON_RIGHT: return MouseButton::Right;
            case GLFW_MOUSE_BUTTON_MIDDLE: return MouseButton::Middle;
            case GLFW_MOUSE_BUTTON_4: return MouseButton::Back;
            case GLFW_MOUSE_BUTTON_5: return MouseButton::Forward;
            default: return MouseButton::Count;
        }
    }

    inline int toGlfwGamepadButton(GamepadButton button)
    {
        switch(button)
        {
            case GamepadButton::A: return GLFW_GAMEPAD_BUTTON_A;
            case GamepadButton::B: return GLFW_GAMEPAD_BUTTON_B;
            case GamepadButton::X: return GLFW_GAMEPAD_BUTTON_X;
            case GamepadButton::Y: return GLFW_GAMEPAD_BUTTON_Y;
            case GamepadButton::LeftBumper: return GLFW_GAMEPAD_BUTTON_LEFT_BUMPER;
            case GamepadButton::RightBumper: return GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER;
            case GamepadButton::Back: return GLFW_GAMEPAD_BUTTON_BACK;
            case GamepadButton::Start: return GLFW_GAMEPAD_BUTTON_START;
            case GamepadButton::Guide: return GLFW_GAMEPAD_BUTTON_GUIDE;
            case GamepadButton::LeftThumb: return GLFW_GAMEPAD_BUTTON_LEFT_THUMB;
            case GamepadButton::RightThumb: return GLFW_GAMEPAD_BUTTON_RIGHT_THUMB;
            case GamepadButton::DpadUp: return GLFW_GAMEPAD_BUTTON_DPAD_UP;
            case GamepadButton::DpadRight: return GLFW_GAMEPAD_BUTTON_DPAD_RIGHT;
            case GamepadButton::DpadDown: return GLFW_GAMEPAD_BUTTON_DPAD_DOWN;
            case GamepadButton::DpadLeft: return GLFW_GAMEPAD_BUTTON_DPAD_LEFT;
            default: return -1;
        }
    }

    inline int toGlfwGamepadAxis(GamepadAxis axis)
    {
        switch(axis)
        {
            case GamepadAxis::LeftX: return GLFW_GAMEPAD_AXIS_LEFT_X;
            case GamepadAxis::LeftY: return GLFW_GAMEPAD_AXIS_LEFT_Y;
            case GamepadAxis::RightX: return GLFW_GAMEPAD_AXIS_RIGHT_X;
            case GamepadAxis::RightY: return GLFW_GAMEPAD_AXIS_RIGHT_Y;
            case GamepadAxis::LeftTrigger: return GLFW_GAMEPAD_AXIS_LEFT_TRIGGER;
            case GamepadAxis::RightTrigger: return GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER;
            default: return -1;
        }
    }

} //namespace vlx::platform

#endif //VLX_PLATFORM_GLFW_INPUT_HPP
