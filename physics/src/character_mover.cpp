#include "character_mover.hpp"

#include "collision_layers.hpp"
#include "jolt_math.hpp"
#include "jolt_shape.hpp"
#include "world_impl.hpp"

#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace vlx::physics
{
    class SolidBodies final : public JPH::BodyFilter
    {
    public:
        SolidBodies(World& world, const JPH::Body& own, const physics::BodyFilter& filter) : m_world(world), m_own(own), m_filter(filter)
        {

        }

        bool ShouldCollide(const JPH::BodyID& id) const override
        {
            return id != m_own.GetID();
        }

        bool ShouldCollideLocked(const JPH::Body& body) const override
        {
            return !body.IsSensor() && (!m_filter || m_filter(World::Impl::getHandle(m_world, body)));
        }

    private:
        World& m_world;
        const JPH::Body& m_own;
        const physics::BodyFilter& m_filter;
    };

    CharacterMover::CharacterMover(World& world, JPH::PhysicsSystem& system, const CharacterDesc& desc, const JPH::Body& body)
        : CharacterMover(world, system, desc, body, makeSettings(desc))
    {

    }

    CharacterMover::CharacterMover(World& world, JPH::PhysicsSystem& system, const CharacterDesc& desc, const JPH::Body& body, const JPH::CharacterVirtualSettings& settings)
        : m_world(world), m_system(system), m_body(body), m_character(&settings, toJolt(desc.position), toJolt(desc.rotation).GetTwist(JPH::Vec3::sAxisY()), &system)
    {
        m_filter = desc.filter;
        m_gravityScale = desc.gravityScale;
        m_stepHeight = std::max(desc.stepHeight, 0.0f);
        m_liftForSteps = std::max(m_stepHeight - desc.capsule.radius * (1.0f - std::cos(desc.steepestSlope)), 0.0f);
        m_velocity = toJolt(desc.velocity);
        m_upSpeed = desc.velocity.y;
        m_timeInAir = desc.isOnGround ? 0.0f : k_shortTime;
        m_character.SetListener(this);
    }

    JPH::CharacterVirtualSettings CharacterMover::makeSettings(const CharacterDesc& desc)
    {
        const float lowestBallCenter = desc.center.y - std::max(desc.capsule.height * 0.5f - desc.capsule.radius, 0.0f);

        JPH::CharacterVirtualSettings settings;
        settings.mShape = createJoltGeometry({desc.capsule});
        settings.mShapeOffset = toJolt(desc.center);
        settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -lowestBallCenter);
        settings.mMaxSlopeAngle = desc.steepestSlope;
        settings.mMass = desc.mass;
        settings.mMaxStrength = desc.strength;
        settings.mCharacterPadding = k_gap;
        return settings;
    }

    const JPH::Body& CharacterMover::getBody() const
    {
        return m_body;
    }

    void CharacterMover::walk(JPH::Vec3Arg velocity)
    {
        m_walk = JPH::Vec3(velocity.GetX(), 0.0f, velocity.GetZ());
    }

    void CharacterMover::jump(float speed)
    {
        m_jump = speed;
    }

    bool CharacterMover::isOnGround() const
    {
        return m_timeInAir < k_shortTime;
    }

    bool CharacterMover::touchesGround() const
    {
        return m_character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    }

    JPH::Vec3 CharacterMover::getWalkVelocity() const
    {
        return m_walk;
    }

    JPH::Vec3 CharacterMover::getVelocity() const
    {
        return m_velocity;
    }

    JPH::Vec3 CharacterMover::getPosition() const
    {
        return m_character.GetPosition();
    }

    JPH::Quat CharacterMover::getRotation() const
    {
        return m_character.GetRotation();
    }

    void CharacterMover::setPosition(JPH::Vec3Arg position)
    {
        m_character.SetPosition(position);
        m_isPlacedAnew = true;
        m_timeInAir = k_shortTime;
    }

    void CharacterMover::setRotation(JPH::QuatArg rotation)
    {
        m_character.SetRotation(rotation.GetTwist(JPH::Vec3::sAxisY()));
    }

    bool CharacterMover::update(float deltaTime, JPH::TempAllocator& memory)
    {
        constexpr float k_extraStepDown = 0.1f;

        const JPH::DefaultBroadPhaseLayerFilter trees = m_system.GetDefaultBroadPhaseLayerFilter(k_movingLayer);
        const JPH::DefaultObjectLayerFilter layers = m_system.GetDefaultLayerFilter(k_movingLayer);
        const SolidBodies bodies(m_world, m_body, m_filter);
        const JPH::ShapeFilter shapes;
        const JPH::Vec3 gravity = m_system.GetGravity() * m_gravityScale;
        const JPH::Vec3 before = m_character.GetPosition();

        JPH::CharacterVirtual::ExtendedUpdateSettings steps;
        steps.mWalkStairsStepUp = JPH::Vec3(0.0f, m_liftForSteps, 0.0f);
        steps.mStickToFloorStepDown = JPH::Vec3(0.0f, -m_stepHeight - k_extraStepDown, 0.0f);

        m_hits.clear();
        m_character.StartTrackingContactChanges();

        if(std::exchange(m_isPlacedAnew, false))
            m_character.RefreshContacts(trees, layers, bodies, shapes, memory);

        chooseVelocity(gravity, deltaTime);

        m_isMoving = true;
        m_character.ExtendedUpdate(deltaTime, gravity, steps, trees, layers, bodies, shapes, memory);
        m_isMoving = false;
        m_character.FinishTrackingContactChanges();

        m_velocity = (m_character.GetPosition() - before) / deltaTime;
        m_timeInAir = touchesGround() ? 0.0f : m_timeInAir + deltaTime;

        if(m_upSpeed > 0.0f)
            m_upSpeed = std::clamp(m_velocity.GetY(), 0.0f, m_upSpeed);

        return m_character.GetPosition() != before;
    }

    void CharacterMover::chooseVelocity(JPH::Vec3Arg gravity, float deltaTime)
    {
        constexpr float k_risingSpeed = 0.1f;
        constexpr float k_maxFallSpeed = 500.0f;

        const JPH::Vec3 ground = findGroundVelocity();
        const bool isStanding = touchesGround() && m_upSpeed - ground.GetY() < k_risingSpeed;
        const float jump = std::exchange(m_jump, 0.0f);

        if(isStanding)
        {
            m_carry = ground;
            m_upSpeed = ground.GetY();
        }

        if(jump > 0.0f)
        {
            m_upSpeed = jump + (isStanding ? ground.GetY() : 0.0f);
            m_timeInAir = k_shortTime;
        }

        m_standsStill = isStanding && jump <= 0.0f && m_walk.IsNearZero();
        m_upSpeed = std::max(m_upSpeed + gravity.GetY() * deltaTime, -k_maxFallSpeed);
        m_character.SetLinearVelocity(JPH::Vec3(m_carry.GetX() + m_walk.GetX(), m_upSpeed, m_carry.GetZ() + m_walk.GetZ()));
    }

    JPH::Vec3 CharacterMover::findGroundVelocity()
    {
        constexpr float k_tremble = 0.005f;

        m_character.UpdateGroundVelocity();
        m_ground = m_character.GetGroundBodyID();
        const JPH::Vec3 velocity = m_character.GetGroundVelocity();
        const JPH::Body* body = m_system.GetBodyLockInterfaceNoLock().TryGetBody(m_ground);
        const bool trembles = body && body->IsDynamic() && velocity.LengthSq() < k_tremble * k_tremble;
        return trembles ? JPH::Vec3::sZero() : velocity;
    }

    JPH::Vec3 CharacterMover::findCarryingVelocity()
    {
        if(!touchesGround())
            return JPH::Vec3::sZero();

        const JPH::Vec3 velocity = findGroundVelocity();
        const JPH::Body* body = m_system.GetBodyLockInterfaceNoLock().TryGetBody(m_ground);
        return body && body->IsDynamic() ? JPH::Vec3(0.0f, std::max(velocity.GetY(), 0.0f), 0.0f) : velocity;
    }

    void CharacterMover::reportTouches(TouchTracker& touches)
    {
        std::erase_if(m_touching, [&touches](const Known& known) { return !touches.isTouching(known.touch); });

        const auto isSame = [](const Hit& hit, const Known& known) { return hit.body == known.body && hit.shape == known.shape; };

        std::erase_if(m_touching, [&](const Known& known)
        {
            if(std::ranges::any_of(m_hits, [&](const Hit& hit) { return isSame(hit, known); }) || isNear(known))
                return false;

            touches.end(known.touch);
            return true;
        });

        for(const Hit& hit : m_hits)
        {
            if(std::ranges::none_of(m_touching, [&](const Known& known) { return isSame(hit, known); }))
                m_touching.push_back({hit.body, hit.shape, touches.startForCharacter(makeTouch(hit), m_body.GetID(), hit.body)});
        }
    }

    bool CharacterMover::isNear(const Known& known) const
    {
        constexpr float k_keepDistance = 0.01f;

        const JPH::Body* body = m_system.GetBodyLockInterfaceNoLock().TryGetBody(known.body);

        return body && std::ranges::any_of(m_character.GetActiveContacts(), [&](const JPH::CharacterContact& contact)
        {
            return contact.mBodyB == known.body && contact.mDistance < k_keepDistance && getShapeIndex(*body, contact.mSubShapeIDB) == known.shape;
        });
    }

    Touch CharacterMover::makeTouch(const Hit& hit) const
    {
        Touch touch;
        touch.first = World::Impl::getHandle(m_world, m_body);
        touch.second = World::Impl::getHandle(m_world, *m_system.GetBodyLockInterfaceNoLock().TryGetBody(hit.body));
        touch.secondShape = hit.shape;
        touch.firstPoint = fromJolt(hit.point);
        touch.secondPoint = fromJolt(hit.point);
        touch.normal = fromJolt(-hit.normal);
        touch.speed = hit.speed;
        return touch;
    }

    bool CharacterMover::canCarry(const JPH::Body& body) const
    {
        return body.GetMotionProperties()->GetInverseMass() * m_character.GetMass() <= 1.0f;
    }

    void CharacterMover::takeContact(const JPH::CharacterContact& contact, JPH::CharacterContactSettings& settings)
    {
        const JPH::Body* body = m_system.GetBodyLockInterfaceNoLock().TryGetBody(contact.mBodyB);

        if(!body)
            return;

        const bool isStoodOn = contact.mBodyB == m_ground && !m_character.IsSlopeTooSteep(contact.mSurfaceNormal);
        settings.mCanPushCharacter = !body->IsDynamic() || isStoodOn;
        settings.mCanReceiveImpulses = !isStoodOn;

        const JPH::Vec3 approach = m_world.m_impl->getPointVelocity(*body, contact.mPosition) - m_character.GetLinearVelocity();
        m_hits.push_back({contact.mBodyB, getShapeIndex(*body, contact.mSubShapeIDB), contact.mPosition, contact.mContactNormal, std::max(approach.Dot(contact.mContactNormal), 0.0f)});
    }

    void CharacterMover::OnAdjustBodyVelocity(const JPH::CharacterVirtual*, const JPH::Body& body, JPH::Vec3& velocity, JPH::Vec3& spin)
    {
        if(m_isMoving && (body.IsKinematic() || body.GetID() == m_ground))
        {
            velocity = JPH::Vec3::sZero();
            spin = JPH::Vec3::sZero();
        }

        if(!m_isMoving && body.IsDynamic())
        {
            const bool carries = canCarry(body);
            velocity = carries ? velocity : JPH::Vec3(0.0f, velocity.GetY(), 0.0f);
            spin = JPH::Vec3(0.0f, carries ? spin.GetY() : 0.0f, 0.0f);
        }
    }

    void CharacterMover::OnContactAdded(const JPH::CharacterVirtual*, const JPH::CharacterContact& contact, JPH::CharacterContactSettings& settings)
    {
        takeContact(contact, settings);
    }

    void CharacterMover::OnContactPersisted(const JPH::CharacterVirtual*, const JPH::CharacterContact& contact, JPH::CharacterContactSettings& settings)
    {
        takeContact(contact, settings);
    }

    void CharacterMover::OnContactSolve(const JPH::CharacterVirtual*, const JPH::BodyID&, const JPH::SubShapeID&, JPH::RVec3Arg, JPH::Vec3Arg normal, JPH::Vec3Arg, const JPH::PhysicsMaterial*, JPH::Vec3Arg, JPH::Vec3& newVelocity)
    {
        if(m_standsStill && !m_character.IsSlopeTooSteep(normal))
            newVelocity = m_carry - m_carry.Dot(normal) * normal + newVelocity.Dot(normal) * normal;
    }
} //namespace vlx::physics
