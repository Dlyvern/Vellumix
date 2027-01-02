#include "vellumix/physics/body.hpp"

#include "jolt_math.hpp"
#include "world_impl.hpp"

namespace vlx::physics
{
    Body::Body(World* world, BodyId id) : m_world(world), m_id(id)
    {

    }

    bool Body::isValid() const
    {
        return World::Impl::find(*this) != nullptr;
    }

    BodyId Body::getId() const
    {
        return m_id;
    }

    BodyType Body::getType() const
    {
        const JPH::Body* body = World::Impl::find(*this);

        if(!body || body->IsStatic())
            return BodyType::Static;

        return body->IsKinematic() ? BodyType::Kinematic : BodyType::Dynamic;
    }

    math::Vec3 Body::getPosition() const
    {
        const JPH::Body* body = World::Impl::find(*this);
        return body ? fromJolt(body->GetPosition()) : math::Vec3(0.0f);
    }

    math::Quat Body::getRotation() const
    {
        const JPH::Body* body = World::Impl::find(*this);
        return fromJolt(body ? body->GetRotation() : JPH::Quat::sIdentity());
    }

    void Body::setTransform(const math::Vec3& position, const math::Quat& rotation)
    {
        const JPH::Body* body = World::Impl::find(*this);

        if(!body)
            return;

        World::Impl& world = *m_world->m_impl;
        world.wakeTouching(*body);
        world.system.GetBodyInterfaceNoLock().SetPositionAndRotation(body->GetID(), toJolt(position), toJolt(rotation), JPH::EActivation::Activate);

        if(body->IsStatic())
            world.wakeTouching(*body);
    }

    void Body::moveTo(const math::Vec3& position, const math::Quat& rotation, float deltaTime)
    {
        const JPH::Body* body = World::Impl::find(*this);

        if(!body)
            return;

        if(body->IsStatic() || !(deltaTime > 0.0f))
        {
            setTransform(position, rotation);
            return;
        }

        const JPH::MotionProperties& motion = *body->GetMotionProperties();
        const float speed = (toJolt(position) - body->GetPosition()).Length() / deltaTime;
        const float turnSpeed = (toJolt(rotation) * body->GetRotation().Conjugated()).GetAngularVelocity(deltaTime).Length();

        if(speed > motion.GetMaxLinearVelocity() || turnSpeed > motion.GetMaxAngularVelocity())
        {
            setTransform(position, rotation);
            setLinearVelocity(math::Vec3(0.0f));
            setAngularVelocity(math::Vec3(0.0f));
            return;
        }

        m_world->m_impl->system.GetBodyInterfaceNoLock().MoveKinematic(body->GetID(), toJolt(position), toJolt(rotation), deltaTime);
    }

    math::Vec3 Body::getLinearVelocity() const
    {
        const JPH::Body* body = World::Impl::find(*this);
        return body && !body->IsStatic() ? fromJolt(body->GetLinearVelocity()) : math::Vec3(0.0f);
    }

    math::Vec3 Body::getAngularVelocity() const
    {
        const JPH::Body* body = World::Impl::find(*this);
        return body && !body->IsStatic() ? fromJolt(body->GetAngularVelocity()) : math::Vec3(0.0f);
    }

    void Body::setLinearVelocity(const math::Vec3& velocity)
    {
        if(const JPH::Body* body = World::Impl::find(*this))
            m_world->m_impl->system.GetBodyInterfaceNoLock().SetLinearVelocity(body->GetID(), toJolt(velocity));
    }

    void Body::setAngularVelocity(const math::Vec3& velocity)
    {
        if(const JPH::Body* body = World::Impl::find(*this))
            m_world->m_impl->system.GetBodyInterfaceNoLock().SetAngularVelocity(body->GetID(), toJolt(velocity));
    }

    void Body::addForce(const math::Vec3& force)
    {
        if(JPH::Body* body = World::Impl::findDynamic(*this))
        {
            body->AddForce(toJolt(force));
            m_world->m_impl->wake(*body);
        }
    }

    void Body::addForceAt(const math::Vec3& force, const math::Vec3& point)
    {
        if(JPH::Body* body = World::Impl::findDynamic(*this))
        {
            body->AddForce(toJolt(force), toJolt(point));
            m_world->m_impl->wake(*body);
        }
    }

    void Body::addTorque(const math::Vec3& torque)
    {
        if(JPH::Body* body = World::Impl::findDynamic(*this))
        {
            body->AddTorque(toJolt(torque));
            m_world->m_impl->wake(*body);
        }
    }

    void Body::addImpulse(const math::Vec3& impulse)
    {
        if(JPH::Body* body = World::Impl::findDynamic(*this))
        {
            body->AddImpulse(toJolt(impulse));
            m_world->m_impl->wake(*body);
        }
    }

    void Body::addImpulseAt(const math::Vec3& impulse, const math::Vec3& point)
    {
        if(JPH::Body* body = World::Impl::findDynamic(*this))
        {
            body->AddImpulse(toJolt(impulse), toJolt(point));
            m_world->m_impl->wake(*body);
        }
    }

    void Body::addAngularImpulse(const math::Vec3& impulse)
    {
        if(JPH::Body* body = World::Impl::findDynamic(*this))
        {
            body->AddAngularImpulse(toJolt(impulse));
            m_world->m_impl->wake(*body);
        }
    }

    bool Body::isAwake() const
    {
        const JPH::Body* body = World::Impl::find(*this);
        return body && body->IsActive();
    }

    void Body::wake()
    {
        if(const JPH::Body* body = World::Impl::find(*this))
            m_world->m_impl->wake(*body);
    }

    void Body::destroy()
    {
        if(isValid())
            m_world->m_impl->destroy(m_id);
    }
} //namespace vlx::physics
