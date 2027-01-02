#ifndef VLX_ENGINE_COMPONENTS_PHYSICS_HPP
#define VLX_ENGINE_COMPONENTS_PHYSICS_HPP

#include "vellumix/math/math.hpp"

namespace vlx::engine::components
{
    struct RigidBody
    {
        float mass{1.0f};
        float gravityScale{1.0f};
        float linearDamping{0.05f};
        float angularDamping{0.05f};
        bool kinematic{false};
        bool continuousCollision{false};
        bool lockRotation{false};

        bool operator==(const RigidBody&) const = default;
    };

    struct BoxCollider
    {
        math::Vec3 center{0.0f};
        math::Vec3 size{1.0f};
        float friction{0.5f};
        float bounciness{0.0f};
        bool trigger{false};

        bool operator==(const BoxCollider&) const = default;
    };

    struct SphereCollider
    {
        math::Vec3 center{0.0f};
        float radius{0.5f};
        float friction{0.5f};
        float bounciness{0.0f};
        bool trigger{false};

        bool operator==(const SphereCollider&) const = default;
    };

    struct CapsuleCollider
    {
        math::Vec3 center{0.0f};
        float radius{0.5f};
        float height{2.0f};
        float friction{0.5f};
        float bounciness{0.0f};
        bool trigger{false};

        bool operator==(const CapsuleCollider&) const = default;
    };

    struct Character
    {
        math::Vec3 center{0.0f, 0.9f, 0.0f};
        float radius{0.3f};
        float height{1.8f};
        float steepestSlope{50.0f};
        float stepHeight{0.4f};
        float mass{75.0f};
        float strength{300.0f};
        float gravityScale{1.0f};

        bool operator==(const Character&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_PHYSICS_HPP
