#ifndef VLX_ENGINE_INPUT_GAME_INPUT_HPP
#define VLX_ENGINE_INPUT_GAME_INPUT_HPP

#include "input_map.hpp"

#include <string_view>
#include <vector>

namespace vlx::engine
{
    class GameInput
    {
    public:
        GameInput() = default;
        GameInput(const GameInput&) = delete;
        GameInput& operator=(const GameInput&) = delete;

        ButtonAction findButton(std::string_view name) const;
        AxisAction findAxis(std::string_view name) const;
        Axis2DAction findAxis2D(std::string_view name) const;

        bool isDown(ButtonAction action) const;
        bool wasPressed(ButtonAction action) const;
        bool wasReleased(ButtonAction action) const;

        float get(AxisAction action) const;
        math::Vec2 get(Axis2DAction action) const;

        const platform::Input& getRaw() const;

        void setMouseLocked(bool locked);
        bool isMouseLocked() const;

    private:
        friend class Simulation;

        struct ButtonState
        {
            bool down{false};
            bool pressed{false};
            bool released{false};
        };

        struct AxisState
        {
            math::Vec2 frame{0.0f};
            math::Vec2 held{0.0f};
            math::Vec2 motion{0.0f};
        };

        using AxisData = AxisAction::Data;

        void start(InputMap& map);
        void beginFrame(const platform::Input& raw, float deltaTime, float fixedDeltaTime);
        void beginFixedStep();
        void endFixedStep();

        const ButtonState* findState(ButtonAction action) const;
        math::Vec2 read(const std::vector<AxisState>& states, const AxisData* axis) const;
        void updateButtons();
        void updateAxes(const std::deque<AxisData>& axes, std::vector<AxisState>& states, float deltaTime, float fixedDeltaTime);
        math::Vec2 readHeld(const AxisData& axis, float deltaTime) const;
        math::Vec2 readMotion(const AxisData& axis, float deltaTime) const;

        InputMap* m_map{nullptr};
        const platform::Input* m_raw{nullptr};
        std::vector<ButtonState> m_buttons;
        std::vector<ButtonState> m_fixedButtons;
        std::vector<AxisState> m_axes;
        std::vector<AxisState> m_axes2D;
        bool m_inFixedStep{false};
        bool m_mouseLocked{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_INPUT_GAME_INPUT_HPP
