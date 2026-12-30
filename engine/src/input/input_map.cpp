#include "engine/input/input_map.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        float getAxis(const platform::Input& input, platform::GamepadAxis axis)
        {
            float result = 0.0f;

            for(uint32_t gamepad = 0; gamepad < platform::Input::k_maxGamepads; ++gamepad)
                if(const float value = input.getAxis(gamepad, axis); std::abs(value) > std::abs(result))
                    result = value;

            return result;
        }

        math::Vec2 getStick(const platform::Input& input, Stick stick)
        {
            using platform::GamepadAxis;

            const bool left = stick == Stick::Left;
            math::Vec2 result{0.0f};

            for(uint32_t gamepad = 0; gamepad < platform::Input::k_maxGamepads; ++gamepad)
            {
                const math::Vec2 value(input.getAxis(gamepad, left ? GamepadAxis::LeftX : GamepadAxis::RightX), input.getAxis(gamepad, left ? GamepadAxis::LeftY : GamepadAxis::RightY));

                if(glm::length(value) > glm::length(result))
                    result = value;
            }

            return result / std::max(glm::length(result), 1.0f);
        }

        float getDirection(const platform::Input& input, platform::Key positive, platform::Key negative)
        {
            return static_cast<float>(input.isDown(positive)) - static_cast<float>(input.isDown(negative));
        }

        template<typename Data>
        Data* findByName(std::deque<Data>& actions, std::string_view name)
        {
            const auto found = std::ranges::find(actions, name, &Data::name);
            return found != actions.end() ? &*found : nullptr;
        }

        template<typename Data>
        Data* addByName(std::deque<Data>& actions, std::string name, const void* owner)
        {
            if(Data* existing = findByName(actions, name))
            {
                VLX_WARN("The input map already has an action \"{}\" of this kind", name);
                return existing;
            }

            return &actions.emplace_back(Data{std::move(name), actions.size(), {}, owner});
        }

        template<typename Data>
        void removeByOwner(std::deque<Data>& actions, const void* owner)
        {
            std::erase_if(actions, [owner](const Data& action) { return action.owner == owner; });

            for(size_t i = 0; i < actions.size(); ++i)
                actions[i].index = i;
        }
    } //namespace

    ButtonBinding::ButtonBinding(Source source) : m_source(source)
    {

    }

    ButtonBinding& ButtonBinding::threshold(float value)
    {
        m_threshold = value;
        return *this;
    }

    bool ButtonBinding::isDown(const platform::Input& input) const
    {
        return std::visit([&](auto source)
        {
            if constexpr(std::is_same_v<decltype(source), platform::GamepadAxis>)
            {
                const float value = getAxis(input, source);
                return m_threshold < 0.0f ? value <= m_threshold : value >= m_threshold;
            }
            else if constexpr(std::is_same_v<decltype(source), platform::GamepadButton>)
            {
                for(uint32_t gamepad = 0; gamepad < platform::Input::k_maxGamepads; ++gamepad)
                    if(input.isDown(gamepad, source))
                        return true;

                return false;
            }
            else
            {
                return input.isDown(source);
            }
        }, m_source);
    }

    bool ButtonBinding::wasPressed(const platform::Input& input) const
    {
        return std::visit([&](auto source)
        {
            if constexpr(std::is_same_v<decltype(source), platform::GamepadAxis>)
            {
                return isDown(input);
            }
            else if constexpr(std::is_same_v<decltype(source), platform::GamepadButton>)
            {
                for(uint32_t gamepad = 0; gamepad < platform::Input::k_maxGamepads; ++gamepad)
                    if(input.wasPressed(gamepad, source))
                        return true;

                return false;
            }
            else
            {
                return input.wasPressed(source);
            }
        }, m_source);
    }

    AxisBinding::AxisBinding(Source source) : m_source(source)
    {

    }

    AxisBinding& AxisBinding::deadzone(float size)
    {
        m_deadzone = std::clamp(size, 0.0f, 0.99f);
        return *this;
    }

    AxisBinding& AxisBinding::scale(float factor)
    {
        m_scale *= factor;
        return *this;
    }

    AxisBinding& AxisBinding::invert()
    {
        m_scale = -m_scale;
        return *this;
    }

    AxisBinding& AxisBinding::perSecond()
    {
        m_perSecond = true;
        return *this;
    }

    bool AxisBinding::isMotion() const
    {
        return std::holds_alternative<MouseDelta>(m_source) || std::holds_alternative<MouseScroll>(m_source);
    }

    math::Vec2 AxisBinding::read(const platform::Input& input, float deltaTime) const
    {
        math::Vec2 value = std::visit([&](auto source) -> math::Vec2
        {
            using Type = decltype(source);

            if constexpr(std::is_same_v<Type, platform::Key>)
                return {static_cast<float>(input.isDown(source)), 0.0f};
            else if constexpr(std::is_same_v<Type, Keys>)
                return {getDirection(input, source.positive, source.negative), 0.0f};
            else if constexpr(std::is_same_v<Type, platform::GamepadAxis>)
                return {getAxis(input, source), 0.0f};
            else if constexpr(std::is_same_v<Type, MouseScroll>)
                return {input.getScrollDelta(), 0.0f};
            else if constexpr(std::is_same_v<Type, Stick>)
                return getStick(input, source);
            else if constexpr(std::is_same_v<Type, MouseDelta>)
                return input.getMouseDelta() * math::Vec2(1.0f, -1.0f);
            else
            {
                const math::Vec2 direction(getDirection(input, source.right, source.left), getDirection(input, source.up, source.down));
                return direction / std::max(glm::length(direction), 1.0f);
            }
        }, m_source);

        if(m_deadzone > 0.0f)
        {
            const float length = glm::length(value);
            value = length > m_deadzone ? value / length * (length - m_deadzone) / (1.0f - m_deadzone) : math::Vec2(0.0f);
        }

        return value * m_scale * (m_perSecond ? deltaTime : 1.0f);
    }

    ButtonAction::ButtonAction(Data* data) : m_data(data)
    {

    }

    ButtonBinding& ButtonAction::bind(platform::Key key)
    {
        return add(key);
    }

    ButtonBinding& ButtonAction::bind(platform::MouseButton button)
    {
        return add(button);
    }

    ButtonBinding& ButtonAction::bind(platform::GamepadButton button)
    {
        return add(button);
    }

    ButtonBinding& ButtonAction::bind(platform::GamepadAxis axis)
    {
        return add(axis);
    }

    bool ButtonAction::isValid() const
    {
        return m_data != nullptr;
    }

    ButtonBinding& ButtonAction::add(ButtonBinding::Source source)
    {
        if(m_data)
            return m_data->bindings.emplace_back(source);

        VLX_ERROR("Can not bind a button action that is not in an input map");
        static ButtonBinding s_unused(source);
        return s_unused;
    }

    AxisAction::AxisAction(Data* data) : m_data(data)
    {

    }

    AxisBinding& AxisAction::bind(platform::Key key)
    {
        return add(m_data, key);
    }

    AxisBinding& AxisAction::bind(Keys keys)
    {
        return add(m_data, keys);
    }

    AxisBinding& AxisAction::bind(platform::GamepadAxis axis)
    {
        return add(m_data, axis);
    }

    AxisBinding& AxisAction::bind(MouseScroll scroll)
    {
        return add(m_data, scroll);
    }

    bool AxisAction::isValid() const
    {
        return m_data != nullptr;
    }

    AxisBinding& AxisAction::add(Data* data, AxisBinding::Source source)
    {
        if(data)
            return data->bindings.emplace_back(source);

        VLX_ERROR("Can not bind an axis action that is not in an input map");
        static AxisBinding s_unused(source);
        return s_unused;
    }

    Axis2DAction::Axis2DAction(AxisAction::Data* data) : m_data(data)
    {

    }

    AxisBinding& Axis2DAction::bind(Keys2D keys)
    {
        return AxisAction::add(m_data, keys);
    }

    AxisBinding& Axis2DAction::bind(Stick stick)
    {
        return AxisAction::add(m_data, stick);
    }

    AxisBinding& Axis2DAction::bind(MouseDelta delta)
    {
        return AxisAction::add(m_data, delta);
    }

    bool Axis2DAction::isValid() const
    {
        return m_data != nullptr;
    }

    ButtonAction InputMap::addButton(std::string name)
    {
        return ButtonAction(addByName(m_buttons, std::move(name), m_owner));
    }

    AxisAction InputMap::addAxis(std::string name)
    {
        return AxisAction(addByName(m_axes, std::move(name), m_owner));
    }

    Axis2DAction InputMap::addAxis2D(std::string name)
    {
        return Axis2DAction(addByName(m_axes2D, std::move(name), m_owner));
    }

    ButtonAction InputMap::findButton(std::string_view name)
    {
        return ButtonAction(findByName(m_buttons, name));
    }

    AxisAction InputMap::findAxis(std::string_view name)
    {
        return AxisAction(findByName(m_axes, name));
    }

    Axis2DAction InputMap::findAxis2D(std::string_view name)
    {
        return Axis2DAction(findByName(m_axes2D, name));
    }

    void InputMap::setOwner(const void* owner)
    {
        m_owner = owner;
    }

    void InputMap::removeOwner(const void* owner)
    {
        removeByOwner(m_buttons, owner);
        removeByOwner(m_axes, owner);
        removeByOwner(m_axes2D, owner);
    }
} //namespace vlx::engine
