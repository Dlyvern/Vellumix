#include "vellumix/platform/input.hpp"

namespace vlx::platform
{
    bool Input::isDown(Key key) const
    {
        const ButtonState* state = findKey(key);
        return state && state->down;
    }

    bool Input::wasPressed(Key key) const
    {
        const ButtonState* state = findKey(key);
        return state && state->pressed;
    }

    bool Input::wasReleased(Key key) const
    {
        const ButtonState* state = findKey(key);
        return state && state->released;
    }

    bool Input::wasRepeated(Key key) const
    {
        const ButtonState* state = findKey(key);
        return state && state->repeated;
    }

    bool Input::isDown(MouseButton button) const
    {
        const ButtonState* state = findMouseButton(button);
        return state && state->down;
    }

    bool Input::wasPressed(MouseButton button) const
    {
        const ButtonState* state = findMouseButton(button);
        return state && state->pressed;
    }

    bool Input::wasReleased(MouseButton button) const
    {
        const ButtonState* state = findMouseButton(button);
        return state && state->released;
    }

    bool Input::isMouseInside() const
    {
        return m_mouseInside;
    }

    math::Vec2 Input::getMousePosition() const
    {
        return m_mousePosition;
    }

    math::Vec2 Input::getMouseDelta() const
    {
        return m_mouseDelta;
    }

    float Input::getScrollDelta() const
    {
        return m_scrollDelta;
    }

    const std::u32string& Input::getTypedText() const
    {
        return m_typedText;
    }

    Input Input::withoutMouse() const
    {
        Input copy = *this;
        copy.m_mouseInside = false;
        copy.m_scrollDelta = 0.0f;

        for(ButtonState& state : copy.m_mouseButtons)
            state.pressed = false;

        return copy;
    }

    bool Input::isGamepadConnected(uint32_t gamepad) const
    {
        return gamepad < k_maxGamepads && m_gamepads[gamepad].connected;
    }

    const std::string& Input::getGamepadName(uint32_t gamepad) const
    {
        static const std::string k_empty;

        if(!isGamepadConnected(gamepad))
            return k_empty;

        return m_gamepads[gamepad].name;
    }

    bool Input::isDown(uint32_t gamepad, GamepadButton button) const
    {
        const ButtonState* state = findGamepadButton(gamepad, button);
        return state && state->down;
    }

    bool Input::wasPressed(uint32_t gamepad, GamepadButton button) const
    {
        const ButtonState* state = findGamepadButton(gamepad, button);
        return state && state->pressed;
    }

    bool Input::wasReleased(uint32_t gamepad, GamepadButton button) const
    {
        const ButtonState* state = findGamepadButton(gamepad, button);
        return state && state->released;
    }

    float Input::getAxis(uint32_t gamepad, GamepadAxis axis) const
    {
        const auto index = static_cast<size_t>(axis);

        if(!isGamepadConnected(gamepad) || index >= m_gamepads[gamepad].axes.size())
            return 0.0f;

        return m_gamepads[gamepad].axes[index];
    }

    void Input::beginFrame()
    {
        for(ButtonState& state : m_keys)
            state.pressed = state.released = state.repeated = false;

        for(ButtonState& state : m_mouseButtons)
            state.pressed = state.released = false;

        m_mouseDelta = math::Vec2{0.0f};
        m_scrollDelta = 0.0f;
        m_typedText.clear();
    }

    void Input::onKey(Key key, bool down)
    {
        const auto index = static_cast<size_t>(key);

        if(key == Key::Unknown || index >= m_keys.size())
            return;

        setButton(m_keys[index], down);
    }

    void Input::onKeyRepeated(Key key)
    {
        const auto index = static_cast<size_t>(key);

        if(key == Key::Unknown || index >= m_keys.size())
            return;

        m_keys[index].repeated = true;
    }

    void Input::onMouseInside(bool inside)
    {
        m_mouseInside = inside;
    }

    void Input::onMouseButton(MouseButton button, bool down)
    {
        const auto index = static_cast<size_t>(button);

        if(index >= m_mouseButtons.size())
            return;

        setButton(m_mouseButtons[index], down);
    }

    void Input::onMouseMoved(math::Vec2 position)
    {
        if(m_hasMousePosition)
            m_mouseDelta += position - m_mousePosition;

        m_mousePosition = position;
        m_hasMousePosition = true;
    }

    void Input::onScroll(float delta)
    {
        m_scrollDelta += delta;
    }

    void Input::onText(char32_t codepoint)
    {
        m_typedText.push_back(codepoint);
    }

    void Input::skipNextMouseDelta()
    {
        m_hasMousePosition = false;
    }

    void Input::setGamepadDisconnected(uint32_t gamepad)
    {
        if(gamepad < k_maxGamepads)
            m_gamepads[gamepad] = Gamepad{};
    }

    void Input::setGamepad(uint32_t gamepad, const std::string& name,
        const std::array<bool, static_cast<size_t>(GamepadButton::Count)>& buttons,
        const std::array<float, static_cast<size_t>(GamepadAxis::Count)>& axes)
    {
        if(gamepad >= k_maxGamepads)
            return;

        Gamepad& pad = m_gamepads[gamepad];

        if(!pad.connected)
            pad.name = name;

        pad.connected = true;

        for(size_t i = 0; i < buttons.size(); ++i)
        {
            pad.buttons[i].pressed = pad.buttons[i].released = false;
            setButton(pad.buttons[i], buttons[i]);
        }

        pad.axes = axes;
    }

    void Input::setButton(ButtonState& state, bool down)
    {
        if(down && !state.down)
            state.pressed = true;

        if(!down && state.down)
            state.released = true;

        state.down = down;
    }

    const Input::ButtonState* Input::findKey(Key key) const
    {
        const auto index = static_cast<size_t>(key);
        return index < m_keys.size() ? &m_keys[index] : nullptr;
    }

    const Input::ButtonState* Input::findMouseButton(MouseButton button) const
    {
        const auto index = static_cast<size_t>(button);
        return index < m_mouseButtons.size() ? &m_mouseButtons[index] : nullptr;
    }

    const Input::ButtonState* Input::findGamepadButton(uint32_t gamepad, GamepadButton button) const
    {
        const auto index = static_cast<size_t>(button);

        if(!isGamepadConnected(gamepad) || index >= m_gamepads[gamepad].buttons.size())
            return nullptr;

        return &m_gamepads[gamepad].buttons[index];
    }

} //namespace vlx::platform
