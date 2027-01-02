#ifndef VLX_ENGINE_GAME_PHYSICS_HPP
#define VLX_ENGINE_GAME_PHYSICS_HPP

#include "engine/entity.hpp"
#include "engine/ray.hpp"

#include "vellumix/math/math.hpp"

#include <optional>
#include <vector>

namespace vlx::physics
{
    class Body;
    class Character;
} //namespace vlx::physics

namespace vlx::engine
{
    class GamePhysics;
    class PhysicsRunner;

    class GameBody
    {
    public:
        GameBody() = default;

        bool isValid() const;
        Entity getEntity() const;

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

        bool operator==(const GameBody&) const = default;

    private:
        friend class GamePhysics;

        GameBody(GamePhysics& physics, Entity entity);

        physics::Body find() const;
        physics::Body findPushable(const math::Vec3& value, const math::Vec3& point = math::Vec3(0.0f)) const;

        GamePhysics* m_physics{nullptr};
        Entity m_entity;
    };

    class GameCharacter
    {
    public:
        GameCharacter() = default;

        bool isValid() const;
        Entity getEntity() const;

        void walk(const math::Vec3& velocity);
        void jump(float speed);

        bool isOnGround() const;
        math::Vec3 getVelocity() const;

        bool operator==(const GameCharacter&) const = default;

    private:
        friend class GamePhysics;

        GameCharacter(GamePhysics& physics, Entity entity);

        physics::Character find() const;

        GamePhysics* m_physics{nullptr};
        Entity m_entity;
    };

    class GamePhysics
    {
    public:
        GamePhysics() = default;
        GamePhysics(const GamePhysics&) = delete;
        GamePhysics& operator=(const GamePhysics&) = delete;

        GameBody findBody(Entity entity);
        GameCharacter findCharacter(Entity entity);

        std::optional<RayHit> raycast(const Ray& ray);
        std::vector<Entity> findInSphere(const math::Vec3& center, float radius, Entity ignore = {});

    private:
        friend class GameBody;
        friend class GameCharacter;
        friend class Simulation;

        void start(PhysicsRunner& runner);
        void warnAboutPush(Entity entity);
        void warnAboutSearch();

        PhysicsRunner* m_runner{nullptr};
        bool m_hasWarnedAboutPush{false};
        bool m_hasWarnedAboutSearch{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GAME_PHYSICS_HPP
