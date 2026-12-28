#ifndef VLX_PLATFORM_INPUT_HPP
#define VLX_PLATFORM_INPUT_HPP

#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace vlx::platform
{
    enum class Key : uint16_t
    {
        Unknown,

        A, B, C, D, E, F, G, H, I, J, K, L, M,
        N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

        Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,

        F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

        Space,
        Enter,
        Escape,
        Tab,
        Backspace,
        Insert,
        Delete,
        Home,
        End,
        PageUp,
        PageDown,

        Left,
        Right,
        Up,
        Down,

        LeftShift,
        RightShift,
        LeftControl,
        RightControl,
        LeftAlt,
        RightAlt,
        LeftSuper,
        RightSuper,
        Menu,

        CapsLock,
        ScrollLock,
        NumLock,
        PrintScreen,
        Pause,

        Apostrophe,
        Comma,
        Minus,
        Period,
        Slash,
        Semicolon,
        Equal,
        LeftBracket,
        Backslash,
        RightBracket,
        GraveAccent,

        Numpad0, Numpad1, Numpad2, Numpad3, Numpad4,
        Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
        NumpadDecimal,
        NumpadDivide,
        NumpadMultiply,
        NumpadSubtract,
        NumpadAdd,
        NumpadEnter,
        NumpadEqual,

        Count
    };

    enum class MouseButton : uint8_t
    {
        Left,
        Right,
        Middle,
        Back,
        Forward,

        Count
    };

    enum class GamepadButton : uint8_t
    {
        A,
        B,
        X,
        Y,
        LeftBumper,
        RightBumper,
        Back,
        Start,
        Guide,
        LeftThumb,
        RightThumb,
        DpadUp,
        DpadRight,
        DpadDown,
        DpadLeft,

        Count
    };

    enum class GamepadAxis : uint8_t
    {
        LeftX,
        LeftY,
        RightX,
        RightY,
        LeftTrigger,
        RightTrigger,

        Count
    };

    enum class CursorMode
    {
        Normal,
        Hidden,
        Locked
    };

    enum class CursorShape
    {
        Arrow,
        Text,
        Hand,
        ResizeHorizontal,
        ResizeVertical,

        Count
    };

    class Input
    {
    public:
        static constexpr uint32_t k_maxGamepads = 4;

        bool isDown(Key key) const;
        bool wasPressed(Key key) const;
        bool wasReleased(Key key) const;
        bool wasRepeated(Key key) const;

        bool isDown(MouseButton button) const;
        bool wasPressed(MouseButton button) const;
        bool wasReleased(MouseButton button) const;

        bool isMouseInside() const;
        math::Vec2 getMousePosition() const;
        math::Vec2 getMouseDelta() const;
        float getScrollDelta() const;

        const std::u32string& getTypedText() const;

        Input withoutMouse() const;

        bool isGamepadConnected(uint32_t gamepad) const;
        const std::string& getGamepadName(uint32_t gamepad) const;

        bool isDown(uint32_t gamepad, GamepadButton button) const;
        bool wasPressed(uint32_t gamepad, GamepadButton button) const;
        bool wasReleased(uint32_t gamepad, GamepadButton button) const;
        float getAxis(uint32_t gamepad, GamepadAxis axis) const;

    private:
        friend class Window;
        friend class TestInput;

        struct ButtonState
        {
            bool down{false};
            bool pressed{false};
            bool released{false};
            bool repeated{false};
        };

        struct Gamepad
        {
            bool connected{false};
            std::string name;
            std::array<ButtonState, static_cast<size_t>(GamepadButton::Count)> buttons{};
            std::array<float, static_cast<size_t>(GamepadAxis::Count)> axes{};
        };

        void beginFrame();
        void onKey(Key key, bool down);
        void onKeyRepeated(Key key);
        void onMouseInside(bool inside);
        void onMouseButton(MouseButton button, bool down);
        void onMouseMoved(math::Vec2 position);
        void onScroll(float delta);
        void onText(char32_t codepoint);
        void skipNextMouseDelta();
        void setGamepadDisconnected(uint32_t gamepad);
        void setGamepad(uint32_t gamepad, const std::string& name,
            const std::array<bool, static_cast<size_t>(GamepadButton::Count)>& buttons,
            const std::array<float, static_cast<size_t>(GamepadAxis::Count)>& axes);

        static void setButton(ButtonState& state, bool down);

        const ButtonState* findKey(Key key) const;
        const ButtonState* findMouseButton(MouseButton button) const;
        const ButtonState* findGamepadButton(uint32_t gamepad, GamepadButton button) const;

        std::array<ButtonState, static_cast<size_t>(Key::Count)> m_keys{};
        std::array<ButtonState, static_cast<size_t>(MouseButton::Count)> m_mouseButtons{};
        std::array<Gamepad, k_maxGamepads> m_gamepads{};

        math::Vec2 m_mousePosition{0.0f};
        math::Vec2 m_mouseDelta{0.0f};
        float m_scrollDelta{0.0f};
        bool m_hasMousePosition{false};
        bool m_mouseInside{false};

        std::u32string m_typedText;
    };

} //namespace vlx::platform

#endif //VLX_PLATFORM_INPUT_HPP
