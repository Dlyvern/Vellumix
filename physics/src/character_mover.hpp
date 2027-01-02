#ifndef VLX_PHYSICS_CHARACTER_MOVER_HPP
#define VLX_PHYSICS_CHARACTER_MOVER_HPP

#include "touch_tracker.hpp"

#include "vellumix/physics/character.hpp"
#include "vellumix/physics/world.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <cstdint>
#include <vector>

namespace vlx::physics
{
    class CharacterMover final : public JPH::CharacterContactListener
    {
    public:
        static constexpr float k_gap = 0.02f;

        CharacterMover(World& world, JPH::PhysicsSystem& system, const CharacterDesc& desc, const JPH::Body& body);

        const JPH::Body& getBody() const;

        void walk(JPH::Vec3Arg velocity);
        void jump(float speed);
        bool isOnGround() const;
        JPH::Vec3 getWalkVelocity() const;
        JPH::Vec3 getVelocity() const;

        JPH::Vec3 getPosition() const;
        JPH::Quat getRotation() const;
        void setPosition(JPH::Vec3Arg position);
        void setRotation(JPH::QuatArg rotation);

        bool update(float deltaTime, JPH::TempAllocator& memory);
        JPH::Vec3 findCarryingVelocity();
        void reportTouches(TouchTracker& touches);

        void OnAdjustBodyVelocity(const JPH::CharacterVirtual* character, const JPH::Body& body, JPH::Vec3& velocity, JPH::Vec3& spin) override;
        void OnContactAdded(const JPH::CharacterVirtual* character, const JPH::CharacterContact& contact, JPH::CharacterContactSettings& settings) override;
        void OnContactPersisted(const JPH::CharacterVirtual* character, const JPH::CharacterContact& contact, JPH::CharacterContactSettings& settings) override;
        void OnContactSolve(const JPH::CharacterVirtual* character, const JPH::BodyID& body, const JPH::SubShapeID& part, JPH::RVec3Arg point, JPH::Vec3Arg normal,
            JPH::Vec3Arg contactVelocity, const JPH::PhysicsMaterial* material, JPH::Vec3Arg velocity, JPH::Vec3& newVelocity) override;

    private:
        static constexpr float k_shortTime = 0.1f;

        struct Hit
        {
            JPH::BodyID body;
            uint32_t shape{0};
            JPH::Vec3 point = JPH::Vec3::sZero();
            JPH::Vec3 normal = JPH::Vec3::sZero();
            float speed{0.0f};
        };

        struct Known
        {
            JPH::BodyID body;
            uint32_t shape{0};
            TouchId touch;
        };

        CharacterMover(World& world, JPH::PhysicsSystem& system, const CharacterDesc& desc, const JPH::Body& body, const JPH::CharacterVirtualSettings& settings);

        static JPH::CharacterVirtualSettings makeSettings(const CharacterDesc& desc);

        bool touchesGround() const;
        JPH::Vec3 findGroundVelocity();
        void chooseVelocity(JPH::Vec3Arg gravity, float deltaTime);
        bool canCarry(const JPH::Body& body) const;
        void takeContact(const JPH::CharacterContact& contact, JPH::CharacterContactSettings& settings);
        bool isNear(const Known& known) const;
        Touch makeTouch(const Hit& hit) const;

        World& m_world;
        JPH::PhysicsSystem& m_system;
        const JPH::Body& m_body;
        JPH::CharacterVirtual m_character;
        BodyFilter m_filter;
        float m_gravityScale{1.0f};
        float m_stepHeight{0.0f};
        float m_liftForSteps{0.0f};

        JPH::Vec3 m_walk = JPH::Vec3::sZero();
        JPH::Vec3 m_carry = JPH::Vec3::sZero();
        JPH::Vec3 m_velocity = JPH::Vec3::sZero();
        float m_upSpeed{0.0f};
        float m_jump{0.0f};
        float m_timeInAir{0.0f};
        JPH::BodyID m_ground;
        bool m_isPlacedAnew{true};
        bool m_isMoving{false};
        bool m_standsStill{false};

        std::vector<Hit> m_hits;
        std::vector<Known> m_touching;
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_CHARACTER_MOVER_HPP
