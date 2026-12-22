#include "imgui_input.hpp"

#include "imgui.h"

#include <cfloat>

namespace vlx::editor
{
    namespace
    {
        ImGuiKey toImGuiKey(platform::Key key)
        {
            using platform::Key;

            const auto value = static_cast<int>(key);

            if(key >= Key::A && key <= Key::Z)
                return static_cast<ImGuiKey>(ImGuiKey_A + (value - static_cast<int>(Key::A)));

            if(key >= Key::Num0 && key <= Key::Num9)
                return static_cast<ImGuiKey>(ImGuiKey_0 + (value - static_cast<int>(Key::Num0)));

            if(key >= Key::F1 && key <= Key::F12)
                return static_cast<ImGuiKey>(ImGuiKey_F1 + (value - static_cast<int>(Key::F1)));

            if(key >= Key::Numpad0 && key <= Key::Numpad9)
                return static_cast<ImGuiKey>(ImGuiKey_Keypad0 + (value - static_cast<int>(Key::Numpad0)));

            switch(key)
            {
                case Key::Space: return ImGuiKey_Space;
                case Key::Enter: return ImGuiKey_Enter;
                case Key::Escape: return ImGuiKey_Escape;
                case Key::Tab: return ImGuiKey_Tab;
                case Key::Backspace: return ImGuiKey_Backspace;
                case Key::Insert: return ImGuiKey_Insert;
                case Key::Delete: return ImGuiKey_Delete;
                case Key::Home: return ImGuiKey_Home;
                case Key::End: return ImGuiKey_End;
                case Key::PageUp: return ImGuiKey_PageUp;
                case Key::PageDown: return ImGuiKey_PageDown;
                case Key::Left: return ImGuiKey_LeftArrow;
                case Key::Right: return ImGuiKey_RightArrow;
                case Key::Up: return ImGuiKey_UpArrow;
                case Key::Down: return ImGuiKey_DownArrow;
                case Key::LeftShift: return ImGuiKey_LeftShift;
                case Key::RightShift: return ImGuiKey_RightShift;
                case Key::LeftControl: return ImGuiKey_LeftCtrl;
                case Key::RightControl: return ImGuiKey_RightCtrl;
                case Key::LeftAlt: return ImGuiKey_LeftAlt;
                case Key::RightAlt: return ImGuiKey_RightAlt;
                case Key::LeftSuper: return ImGuiKey_LeftSuper;
                case Key::RightSuper: return ImGuiKey_RightSuper;
                case Key::Menu: return ImGuiKey_Menu;
                case Key::CapsLock: return ImGuiKey_CapsLock;
                case Key::ScrollLock: return ImGuiKey_ScrollLock;
                case Key::NumLock: return ImGuiKey_NumLock;
                case Key::PrintScreen: return ImGuiKey_PrintScreen;
                case Key::Pause: return ImGuiKey_Pause;
                case Key::Apostrophe: return ImGuiKey_Apostrophe;
                case Key::Comma: return ImGuiKey_Comma;
                case Key::Minus: return ImGuiKey_Minus;
                case Key::Period: return ImGuiKey_Period;
                case Key::Slash: return ImGuiKey_Slash;
                case Key::Semicolon: return ImGuiKey_Semicolon;
                case Key::Equal: return ImGuiKey_Equal;
                case Key::LeftBracket: return ImGuiKey_LeftBracket;
                case Key::Backslash: return ImGuiKey_Backslash;
                case Key::RightBracket: return ImGuiKey_RightBracket;
                case Key::GraveAccent: return ImGuiKey_GraveAccent;
                case Key::NumpadDecimal: return ImGuiKey_KeypadDecimal;
                case Key::NumpadDivide: return ImGuiKey_KeypadDivide;
                case Key::NumpadMultiply: return ImGuiKey_KeypadMultiply;
                case Key::NumpadSubtract: return ImGuiKey_KeypadSubtract;
                case Key::NumpadAdd: return ImGuiKey_KeypadAdd;
                case Key::NumpadEnter: return ImGuiKey_KeypadEnter;
                case Key::NumpadEqual: return ImGuiKey_KeypadEqual;
                default: return ImGuiKey_None;
            }
        }

        template<typename Button, typename Send>
        void sendTransitions(const platform::Input& input, Button button, Send send)
        {
            const bool pressed = input.wasPressed(button);
            const bool released = input.wasReleased(button);

            if(pressed && released)
            {
                const bool down = input.isDown(button);
                send(!down);
                send(down);
            }
            else if(pressed)
                send(true);
            else if(released)
                send(false);
        }
    }

    void ImguiInput::update(const platform::Window& window, float dt)
    {
        ImGuiIO& io = ImGui::GetIO();
        const platform::Input& input = window.getInput();

        uint32_t windowWidth{0}, windowHeight{0};
        uint32_t framebufferWidth{0}, framebufferHeight{0};
        window.windowSize(windowWidth, windowHeight);
        window.framebufferSize(framebufferWidth, framebufferHeight);

        io.DisplaySize = ImVec2(static_cast<float>(windowWidth), static_cast<float>(windowHeight));

        if(windowWidth > 0 && windowHeight > 0)
            io.DisplayFramebufferScale = ImVec2(
                static_cast<float>(framebufferWidth) / static_cast<float>(windowWidth),
                static_cast<float>(framebufferHeight) / static_cast<float>(windowHeight));

        io.DeltaTime = dt > 0.0f ? dt : 1.0f / 60.0f;

        const bool focused = window.isFocused();

        if(focused != m_focused)
        {
            io.AddFocusEvent(focused);
            m_focused = focused;
        }

        if(window.getCursorMode() == platform::CursorMode::Locked)
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        else
        {
            const math::Vec2 mouse = input.getMousePosition();
            io.AddMousePosEvent(mouse.x, mouse.y);
        }

        for(int i = 0; i < static_cast<int>(platform::MouseButton::Count); ++i)
            sendTransitions(input, static_cast<platform::MouseButton>(i), [&](bool down) { io.AddMouseButtonEvent(i, down); });

        if(input.getScrollDelta() != 0.0f)
            io.AddMouseWheelEvent(0.0f, input.getScrollDelta());

        io.AddKeyEvent(ImGuiMod_Ctrl, input.isDown(platform::Key::LeftControl) || input.isDown(platform::Key::RightControl));
        io.AddKeyEvent(ImGuiMod_Shift, input.isDown(platform::Key::LeftShift) || input.isDown(platform::Key::RightShift));
        io.AddKeyEvent(ImGuiMod_Alt, input.isDown(platform::Key::LeftAlt) || input.isDown(platform::Key::RightAlt));
        io.AddKeyEvent(ImGuiMod_Super, input.isDown(platform::Key::LeftSuper) || input.isDown(platform::Key::RightSuper));

        for(int i = 1; i < static_cast<int>(platform::Key::Count); ++i)
        {
            const auto key = static_cast<platform::Key>(i);
            const ImGuiKey imguiKey = toImGuiKey(key);

            if(imguiKey == ImGuiKey_None)
                continue;

            sendTransitions(input, key, [&](bool down) { io.AddKeyEvent(imguiKey, down); });
        }

        for(const char32_t codepoint : input.getTypedText())
            io.AddInputCharacter(static_cast<unsigned int>(codepoint));
    }

} //namespace vlx::editor
