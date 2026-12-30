#ifndef VLX_TESTS_TEST_INPUT_HPP
#define VLX_TESTS_TEST_INPUT_HPP

#include "vellumix/platform/input.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace vlx::platform
{
    class TestInput
    {
    public:
        void beginFrame()
        {
            m_input.beginFrame();
        }

        void press(Key key)
        {
            m_input.onKey(key, true);
        }

        void release(Key key)
        {
            m_input.onKey(key, false);
        }

        void type(std::u32string_view text)
        {
            for(const char32_t character : text)
                m_input.onText(character);
        }

        void moveMouse(math::Vec2 position)
        {
            m_input.onMouseInside(true);
            m_input.onMouseMoved(position);
        }

        void turnWheel(float delta)
        {
            m_input.onScroll(delta);
        }

        void press(MouseButton button)
        {
            m_input.onMouseButton(button, true);
        }

        void release(MouseButton button)
        {
            m_input.onMouseButton(button, false);
        }

        void moveLeftStick(math::Vec2 position)
        {
            std::array<float, static_cast<size_t>(GamepadAxis::Count)> axes{};
            axes[static_cast<size_t>(GamepadAxis::LeftX)] = position.x;
            axes[static_cast<size_t>(GamepadAxis::LeftY)] = position.y;

            m_input.setGamepad(0, "Test", {}, axes);
        }

        const Input& get() const
        {
            return m_input;
        }

    private:
        Input m_input;
    };
} //namespace vlx::platform

#endif //VLX_TESTS_TEST_INPUT_HPP
