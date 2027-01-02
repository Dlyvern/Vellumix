#include "editor_camera.hpp"

#include "engine/components/static_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_focusDuration = 0.2f;
        constexpr float k_focusMargin = 1.1f;
        constexpr float k_minFocusRadius = 0.05f;
        constexpr float k_emptyEntityRadius = 0.5f;
        constexpr float k_viewDistance = 10000.0f;

        void addBounds(engine::Entity entity, const engine::AssetStore& assets, std::optional<math::AABB>& bounds)
        {
            const engine::components::StaticMesh* staticMesh = entity.get<engine::components::StaticMesh>();

            if(const engine::Mesh* mesh = staticMesh ? assets.get(staticMesh->mesh) : nullptr)
            {
                const math::AABB world = math::transform(mesh->bounds, entity.getWorldMatrix());
                bounds = bounds ? math::merge(*bounds, world) : world;
            }

            entity.eachChild([&](engine::Entity child) { addBounds(child, assets, bounds); });
        }
    } //namespace

    EditorCamera::EditorCamera()
    {
        m_camera.setFar(k_viewDistance);
    }

    void EditorCamera::animate(float dt)
    {
        if(!m_focusing)
            return;

        m_focusTime = std::min(m_focusTime + dt / k_focusDuration, 1.0f);

        const float t = m_focusTime * m_focusTime * (3.0f - 2.0f * m_focusTime);
        m_camera.setPosition(m_focusFrom + (m_focusTo - m_focusFrom) * t);

        if(m_focusTime >= 1.0f)
            m_focusing = false;
    }

    void EditorCamera::focus(const math::Vec3& center, float radius)
    {
        const float halfVertical = math::radians(m_camera.getFOV()) * 0.5f;
        const float halfHorizontal = std::atan(std::tan(halfVertical) * m_camera.getAspect());
        const float halfFov = std::min(halfVertical, halfHorizontal);
        const float distance = std::max(radius, k_minFocusRadius) / std::sin(halfFov) * k_focusMargin;

        m_focusFrom = m_camera.getPosition();
        m_focusTo = center - m_camera.getForward() * distance;
        m_focusTime = 0.0f;
        m_focusing = true;
    }

    void EditorCamera::frame(engine::Entity entity, const engine::AssetStore& assets)
    {
        if(!entity.isValid())
            return;

        std::optional<math::AABB> bounds;
        addBounds(entity, assets, bounds);

        if(bounds)
            focus(math::center(*bounds), math::length(math::extents(*bounds)));
        else
            focus(entity.getWorldPosition(), k_emptyEntityRadius);
    }

    void EditorCamera::visit(const math::Vec3& center, float radius)
    {
        constexpr float k_flattestPitch = -20.0f;

        m_camera.setPitch(std::min(m_camera.getPitch(), k_flattestPitch));
        focus(center, radius);
    }

    void EditorCamera::cancelFocus()
    {
        m_focusing = false;
    }

    void EditorCamera::update(const platform::Input& input, platform::Window& window, float dt)
    {
        if(input.wasPressed(platform::MouseButton::Right))
            window.setCursorMode(platform::CursorMode::Locked);

        if(input.wasReleased(platform::MouseButton::Right))
            window.setCursorMode(platform::CursorMode::Normal);

        if(!input.isDown(platform::MouseButton::Right))
            return;

        m_focusing = false;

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
