#ifndef VLX_ENGINE_INPUT_INPUT_MAP_HPP
#define VLX_ENGINE_INPUT_INPUT_MAP_HPP

#include "vellumix/math/math.hpp"
#include "vellumix/platform/input.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <variant>

namespace vlx::engine
{
    enum class Stick : uint8_t
    {
        Left,
        Right
    };

    struct Keys
    {
        platform::Key positive{};
        platform::Key negative{};
    };

    struct Keys2D
    {
        platform::Key up{};
        platform::Key down{};
        platform::Key left{};
        platform::Key right{};
    };

    struct MouseDelta {};
    struct MouseScroll {};

    class ButtonBinding
    {
    public:
        using Source = std::variant<platform::Key, platform::MouseButton, platform::GamepadButton, platform::GamepadAxis>;

        explicit ButtonBinding(Source source);

        ButtonBinding& threshold(float value);

    private:
        friend class GameInput;

        bool isDown(const platform::Input& input) const;
        bool wasPressed(const platform::Input& input) const;

        Source m_source;
        float m_threshold{0.5f};
    };

    class AxisBinding
    {
    public:
        using Source = std::variant<platform::Key, Keys, platform::GamepadAxis, MouseScroll, Keys2D, Stick, MouseDelta>;

        explicit AxisBinding(Source source);

        AxisBinding& deadzone(float size);
        AxisBinding& scale(float factor);
        AxisBinding& invert();
        AxisBinding& perSecond();

    private:
        friend class GameInput;

        bool isMotion() const;
        math::Vec2 read(const platform::Input& input, float deltaTime) const;

        Source m_source;
        float m_deadzone{0.0f};
        float m_scale{1.0f};
        bool m_perSecond{false};
    };

    class ButtonAction
    {
    public:
        ButtonAction() = default;

        ButtonBinding& bind(platform::Key key);
        ButtonBinding& bind(platform::MouseButton button);
        ButtonBinding& bind(platform::GamepadButton button);
        ButtonBinding& bind(platform::GamepadAxis axis);

        bool isValid() const;

    private:
        friend class InputMap;
        friend class GameInput;

        struct Data
        {
            std::string name;
            size_t index{0};
            std::deque<ButtonBinding> bindings;
            const void* owner{nullptr};
        };

        explicit ButtonAction(Data* data);
        ButtonBinding& add(ButtonBinding::Source source);

        Data* m_data{nullptr};
    };

    class AxisAction
    {
    public:
        AxisAction() = default;

        AxisBinding& bind(platform::Key key);
        AxisBinding& bind(Keys keys);
        AxisBinding& bind(platform::GamepadAxis axis);
        AxisBinding& bind(MouseScroll scroll);

        bool isValid() const;

    private:
        friend class InputMap;
        friend class GameInput;
        friend class Axis2DAction;

        struct Data
        {
            std::string name;
            size_t index{0};
            std::deque<AxisBinding> bindings;
            const void* owner{nullptr};
        };

        explicit AxisAction(Data* data);
        static AxisBinding& add(Data* data, AxisBinding::Source source);

        Data* m_data{nullptr};
    };

    class Axis2DAction
    {
    public:
        Axis2DAction() = default;

        AxisBinding& bind(Keys2D keys);
        AxisBinding& bind(Stick stick);
        AxisBinding& bind(MouseDelta delta);

        bool isValid() const;

    private:
        friend class InputMap;
        friend class GameInput;

        explicit Axis2DAction(AxisAction::Data* data);

        AxisAction::Data* m_data{nullptr};
    };

    class InputMap
    {
    public:
        InputMap() = default;
        InputMap(const InputMap&) = delete;
        InputMap& operator=(const InputMap&) = delete;

        ButtonAction addButton(std::string name);
        AxisAction addAxis(std::string name);
        Axis2DAction addAxis2D(std::string name);

        ButtonAction findButton(std::string_view name);
        AxisAction findAxis(std::string_view name);
        Axis2DAction findAxis2D(std::string_view name);

    private:
        friend class GameInput;
        friend class GameLibraries;

        void setOwner(const void* owner);
        void removeOwner(const void* owner);

        std::deque<ButtonAction::Data> m_buttons;
        std::deque<AxisAction::Data> m_axes;
        std::deque<AxisAction::Data> m_axes2D;
        const void* m_owner{nullptr};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_INPUT_INPUT_MAP_HPP
