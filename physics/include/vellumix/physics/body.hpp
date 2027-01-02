#ifndef VLX_PHYSICS_BODY_HPP
#define VLX_PHYSICS_BODY_HPP

#include "vellumix/physics/shape.hpp"

#include "vellumix/core/handle.hpp"
#include "vellumix/math/math.hpp"

#include <vector>

namespace vlx::physics
{
    class World;

    using BodyId = core::Handle<struct BodyTag>;

    enum class BodyType
    {
        Static,
        Kinematic,
        Dynamic
    };

    struct BodyDesc
    {
        BodyType type{BodyType::Static};
        std::vector<Shape> shapes;
        math::Vec3 position{0.0f};
        math::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        math::Vec3 linearVelocity{0.0f};
        math::Vec3 angularVelocity{0.0f};
        float mass{1.0f};
        float linearDamping{0.05f};
        float angularDamping{0.05f};
        float gravityScale{1.0f};
        bool isTrigger{false};
        bool locksRotation{false};
        bool continuousCollision{false};
        bool canSleep{true};
    };

    class Body
    {
    public:
        Body() = default;

        bool isValid() const;
        BodyId getId() const;
        BodyType getType() const;

        math::Vec3 getPosition() const;
        math::Quat getRotation() const;
        void setTransform(const math::Vec3& position, const math::Quat& rotation);
        void moveTo(const math::Vec3& position, const math::Quat& rotation, float deltaTime);

        math::Vec3 getLinearVelocity() const;
        math::Vec3 getAngularVelocity() const;
        void setLinearVelocity(const math::Vec3& velocity);
        void setAngularVelocity(const math::Vec3& velocity);

        void addForce(const math::Vec3& force);
        void addForceAt(const math::Vec3& force, const math::Vec3& point);
        void addTorque(const math::Vec3& torque);
        void addImpulse(const math::Vec3& impulse);
        void addImpulseAt(const math::Vec3& impulse, const math::Vec3& point);
        void addAngularImpulse(const math::Vec3& impulse);

        bool isAwake() const;
        void wake();

        void destroy();

        bool operator==(const Body&) const = default;

    private:
        friend class World;

        Body(World* world, BodyId id);

        World* m_world{nullptr};
        BodyId m_id;
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_BODY_HPP
