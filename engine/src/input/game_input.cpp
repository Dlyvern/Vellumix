#include "engine/input/game_input.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>

namespace vlx::engine
{
    ButtonAction GameInput::findButton(std::string_view name) const
    {
        const ButtonAction action = m_map ? m_map->findButton(name) : ButtonAction();

        if(!action.isValid())
            VLX_ERROR("The input map has no button \"{}\"", name);

        return action;
    }

    AxisAction GameInput::findAxis(std::string_view name) const
    {
        const AxisAction action = m_map ? m_map->findAxis(name) : AxisAction();

        if(!action.isValid())
            VLX_ERROR("The input map has no axis \"{}\"", name);

        return action;
    }

    Axis2DAction GameInput::findAxis2D(std::string_view name) const
    {
        const Axis2DAction action = m_map ? m_map->findAxis2D(name) : Axis2DAction();

        if(!action.isValid())
            VLX_ERROR("The input map has no 2D axis \"{}\"", name);

        return action;
    }

    bool GameInput::isDown(ButtonAction action) const
    {
        const ButtonState* state = findState(action);
        return state && state->down;
    }

    bool GameInput::wasPressed(ButtonAction action) const
    {
        const ButtonState* state = findState(action);
        return state && state->pressed;
    }

    bool GameInput::wasReleased(ButtonAction action) const
    {
        const ButtonState* state = findState(action);
        return state && state->released;
    }

    float GameInput::get(AxisAction action) const
    {
        return read(m_axes, action.m_data).x;
    }

    math::Vec2 GameInput::get(Axis2DAction action) const
    {
        return read(m_axes2D, action.m_data);
    }

    const platform::Input& GameInput::getRaw() const
    {
        static const platform::Input s_none;
        return m_raw ? *m_raw : s_none;
    }

    void GameInput::setMouseLocked(bool locked)
    {
        m_mouseLocked = locked;
    }

    bool GameInput::isMouseLocked() const
    {
        return m_mouseLocked;
    }

    void GameInput::start(InputMap& map)
    {
        m_map = &map;
        m_raw = nullptr;
        m_buttons.clear();
        m_fixedButtons.clear();
        m_axes.clear();
        m_axes2D.clear();
        m_inFixedStep = false;
        m_mouseLocked = false;
    }

    void GameInput::beginFrame(const platform::Input& raw, float deltaTime, float fixedDeltaTime)
    {
        if(!m_map)
            return;

        m_raw = &raw;
        updateButtons();
        updateAxes(m_map->m_axes, m_axes, deltaTime, fixedDeltaTime);
        updateAxes(m_map->m_axes2D, m_axes2D, deltaTime, fixedDeltaTime);
    }

    void GameInput::beginFixedStep()
    {
        m_inFixedStep = true;
    }

    void GameInput::endFixedStep()
    {
        m_inFixedStep = false;

        for(ButtonState& state : m_fixedButtons)
            state.pressed = state.released = false;

        for(std::vector<AxisState>* states : {&m_axes, &m_axes2D})
            for(AxisState& state : *states)
                state.motion = math::Vec2(0.0f);
    }

    const GameInput::ButtonState* GameInput::findState(ButtonAction action) const
    {
        const std::vector<ButtonState>& states = m_inFixedStep ? m_fixedButtons : m_buttons;
        return action.m_data && action.m_data->index < states.size() ? &states[action.m_data->index] : nullptr;
    }

    math::Vec2 GameInput::read(const std::vector<AxisState>& states, const AxisData* axis) const
    {
        if(!axis || axis->index >= states.size())
            return math::Vec2(0.0f);

        const AxisState& state = states[axis->index];
        return m_inFixedStep ? state.held + state.motion : state.frame;
    }

    void GameInput::updateButtons()
    {
        const std::deque<ButtonAction::Data>& buttons = m_map->m_buttons;
        m_buttons.resize(buttons.size());
        m_fixedButtons.resize(buttons.size());

        for(size_t i = 0; i < buttons.size(); ++i)
        {
            ButtonState& state = m_buttons[i];
            const bool wasDown = state.down;

            state.down = std::ranges::any_of(buttons[i].bindings, [this](const ButtonBinding& binding) { return binding.isDown(*m_raw); });
            state.pressed = !wasDown && std::ranges::any_of(buttons[i].bindings, [this](const ButtonBinding& binding) { return binding.wasPressed(*m_raw); });
            state.released = (wasDown || state.pressed) && !state.down;

            m_fixedButtons[i].down = state.down;
            m_fixedButtons[i].pressed |= state.pressed;
            m_fixedButtons[i].released |= state.released;
        }
    }

    void GameInput::updateAxes(const std::deque<AxisData>& axes, std::vector<AxisState>& states, float deltaTime, float fixedDeltaTime)
    {
        states.resize(axes.size());

        for(size_t i = 0; i < axes.size(); ++i)
        {
            const math::Vec2 motion = readMotion(axes[i], deltaTime);

            states[i].frame = readHeld(axes[i], deltaTime) + motion;
            states[i].held = readHeld(axes[i], fixedDeltaTime);
            states[i].motion += motion;
        }
    }

    math::Vec2 GameInput::readHeld(const AxisData& axis, float deltaTime) const
    {
        math::Vec2 sum{0.0f};
        float longest = 0.0f;

        for(const AxisBinding& binding : axis.bindings)
        {
            if(binding.isMotion())
                continue;

            const math::Vec2 value = binding.read(*m_raw, deltaTime);
            sum += value;
            longest = std::max(longest, glm::length(value));
        }

        const float length = glm::length(sum);
        return length > longest ? sum * (longest / length) : sum;
    }

    math::Vec2 GameInput::readMotion(const AxisData& axis, float deltaTime) const
    {
        math::Vec2 sum{0.0f};

        for(const AxisBinding& binding : axis.bindings)
            if(binding.isMotion())
                sum += binding.read(*m_raw, deltaTime);

        return sum;
    }
} //namespace vlx::engine
