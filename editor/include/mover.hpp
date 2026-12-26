#ifndef VLX_EDITOR_MOVER_HPP
#define VLX_EDITOR_MOVER_HPP

#include "engine/script/script.hpp"

#include "vellumix/math/math.hpp"

#include <cmath>

namespace vlx::editor
{
    class Mover : public engine::script::Script
    {
    public:
        void onStart() override
        {
            m_move = input().findAxis2D("Move");
            m_look = input().findAxis2D("Look");
            m_jump = input().findButton("Jump");
            m_ground = entity().transform().position.y;

            input().setMouseLocked(true);
        }

        void onUpdate(float deltaTime) override
        {
            const math::Vec2 look = input().get(m_look);
            turn(look.x);
            tiltCamera(look.y);

            walk(deltaTime);
            jump(deltaTime);
        }

    private:
        void turn(float degrees)
        {
            math::Quat& rotation = entity().transform().rotation;
            rotation = math::normalize(math::angleAxis(math::radians(-degrees), math::Vec3(0.0f, 1.0f, 0.0f)) * rotation);
        }

        void tiltCamera(float degrees)
        {
            constexpr float k_maxPitch = 89.0f;

            engine::Entity camera = scene().getActiveCamera();

            if(camera != entity() && !camera.isInside(entity()))
                return;

            const math::Vec3 forward = camera.getWorldRotation() * math::Vec3(0.0f, 0.0f, -1.0f);
            const float pitch = math::degrees(std::asin(math::clamp(forward.y, -1.0f, 1.0f)));
            const float newPitch = math::clamp(pitch + degrees, -k_maxPitch, k_maxPitch);

            math::Quat& rotation = camera.transform().rotation;
            rotation = math::normalize(rotation * math::angleAxis(math::radians(newPitch - pitch), math::Vec3(1.0f, 0.0f, 0.0f)));
        }

        void walk(float deltaTime)
        {
            constexpr float k_speed = 4.0f;

            const math::Vec2 move = input().get(m_move);
            const math::Vec3 right = entity().transform().rotation * math::Vec3(1.0f, 0.0f, 0.0f);
            const math::Vec3 forward = math::cross(math::Vec3(0.0f, 1.0f, 0.0f), right);

            entity().transform().position += (right * move.x + forward * move.y) * k_speed * deltaTime;
        }

        void jump(float deltaTime)
        {
            constexpr float k_jumpSpeed = 5.0f;
            constexpr float k_gravity = 12.0f;

            math::Vec3& position = entity().transform().position;

            if(input().wasPressed(m_jump) && position.y <= m_ground)
                m_upSpeed = k_jumpSpeed;

            position.y += m_upSpeed * deltaTime;
            m_upSpeed -= k_gravity * deltaTime;

            if(position.y <= m_ground)
            {
                position.y = m_ground;
                m_upSpeed = 0.0f;
            }
        }

        engine::Axis2DAction m_move;
        engine::Axis2DAction m_look;
        engine::ButtonAction m_jump;
        float m_ground{0.0f};
        float m_upSpeed{0.0f};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MOVER_HPP
