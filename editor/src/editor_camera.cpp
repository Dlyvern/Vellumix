#include "editor_camera.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::editor
{
    void EditorCamera::update(const platform::Input& input, platform::Window& window, float dt)
    {
        if(input.wasPressed(platform::MouseButton::Right))
            window.setCursorMode(platform::CursorMode::Locked);

        if(input.wasReleased(platform::MouseButton::Right))
            window.setCursorMode(platform::CursorMode::Normal);

        if(!input.isDown(platform::MouseButton::Right))
            return;

        const math::Vec2 mouse = input.getMouseDelta();
        m_camera.setYaw(m_camera.getYaw() + mouse.x * m_sensitivity);
        m_camera.setPitch(m_camera.getPitch() - mouse.y * m_sensitivity);

        if(input.getScrollDelta() != 0.0f)
            setSpeed(m_speed * std::pow(1.2f, input.getScrollDelta()));

        const math::Vec3 worldUp{0.0f, 1.0f, 0.0f};
        math::Vec3 move{0.0f};

        if(input.isDown(platform::Key::W)) move += m_camera.getForward();
        if(input.isDown(platform::Key::S)) move -= m_camera.getForward();
        if(input.isDown(platform::Key::D)) move += m_camera.getRight();
        if(input.isDown(platform::Key::A)) move -= m_camera.getRight();
        if(input.isDown(platform::Key::E)) move += worldUp;
        if(input.isDown(platform::Key::Q)) move -= worldUp;

        if(math::length(move) <= 0.0f)
            return;

        const float boost = input.isDown(platform::Key::LeftShift) ? m_boost : 1.0f;

        m_camera.setPosition(m_camera.getPosition() + math::normalize(move) * m_speed * boost * dt);
    }

    engine::Camera& EditorCamera::getCamera()
    {
        return m_camera;
    }

    const engine::Camera& EditorCamera::getCamera() const
    {
        return m_camera;
    }

    float EditorCamera::getSpeed() const
    {
        return m_speed;
    }

    void EditorCamera::setSpeed(float speed)
    {
        m_speed = std::clamp(speed, 0.1f, 500.0f);
    }

    float EditorCamera::getSensitivity() const
    {
        return m_sensitivity;
    }

    void EditorCamera::setSensitivity(float degreesPerPixel)
    {
        m_sensitivity = std::max(degreesPerPixel, 0.001f);
    }

} //namespace vlx::editor
