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

        bool operator==(const RigidBody&) const = default;
    };

    struct BoxCollider
    {
        math::Vec3 center{0.0f};
        math::Vec3 size{1.0f};
        float friction{0.5f};
        float bounciness{0.0f};

        bool operator==(const BoxCollider&) const = default;
    };

    struct SphereCollider
    {
        math::Vec3 center{0.0f};
        float radius{0.5f};
        float friction{0.5f};
        float bounciness{0.0f};

        bool operator==(const SphereCollider&) const = default;
    };

    struct CapsuleCollider
    {
        math::Vec3 center{0.0f};
        float radius{0.5f};
        float height{2.0f};
        float friction{0.5f};
        float bounciness{0.0f};

        bool operator==(const CapsuleCollider&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_PHYSICS_HPP
