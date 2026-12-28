#ifndef VLX_TESTS_TEST_INPUT_HPP
#define VLX_TESTS_TEST_INPUT_HPP

#include "vellumix/platform/input.hpp"

#include <array>
#include <cstddef>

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
