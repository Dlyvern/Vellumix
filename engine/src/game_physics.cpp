#include "engine/game_physics.hpp"

#include "engine/physics_runner.hpp"
#include "entity_name.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vlx::engine
{
    static constexpr float k_maxDistance = 100000.0f;

    static bool isFinite(const math::Vec3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    GameBody::GameBody(GamePhysics& physics, Entity entity) : m_physics(&physics), m_entity(entity)
    {

    }

    bool GameBody::isValid() const
    {
        return find().isValid();
    }

    Entity GameBody::getEntity() const
    {
        return m_entity;
    }

    math::Vec3 GameBody::getLinearVelocity() const
    {
        return find().getLinearVelocity();
    }

    math::Vec3 GameBody::getAngularVelocity() const
    {
        return find().getAngularVelocity();
    }

    void GameBody::setLinearVelocity(const math::Vec3& velocity)
    {
        findPushable(velocity).setLinearVelocity(velocity);
    }

    void GameBody::setAngularVelocity(const math::Vec3& velocity)
    {
        findPushable(velocity).setAngularVelocity(velocity);
    }

    void GameBody::addForce(const math::Vec3& force)
    {
        findPushable(force).addForce(force);
    }

    void GameBody::addForceAt(const math::Vec3& force, const math::Vec3& point)
    {
        findPushable(force, point).addForceAt(force, point);
    }

    void GameBody::addTorque(const math::Vec3& torque)
    {
        findPushable(torque).addTorque(torque);
    }

    void GameBody::addImpulse(const math::Vec3& impulse)
    {
        findPushable(impulse).addImpulse(impulse);
    }

    void GameBody::addImpulseAt(const math::Vec3& impulse, const math::Vec3& point)
    {
        findPushable(impulse, point).addImpulseAt(impulse, point);
    }

    void GameBody::addAngularImpulse(const math::Vec3& impulse)
    {
        findPushable(impulse).addAngularImpulse(impulse);
    }

    physics::Body GameBody::find() const
    {
        return m_physics && m_physics->m_runner ? m_physics->m_runner->findBody(m_entity) : physics::Body();
    }

    physics::Body GameBody::findPushable(const math::Vec3& value, const math::Vec3& point) const
    {
        const physics::Body body = find();

        if(body.getType() != physics::BodyType::Dynamic)
            return {};

        if(isFinite(value) && isFinite(point))
            return body;

        m_physics->warnAboutPush(m_entity);
        return {};
    }

    GameCharacter::GameCharacter(GamePhysics& physics, Entity entity) : m_physics(&physics), m_entity(entity)
    {

    }

    bool GameCharacter::isValid() const
    {
        return find().isValid();
    }

    Entity GameCharacter::getEntity() const
    {
        return m_entity;
    }

    void GameCharacter::walk(const math::Vec3& velocity)
    {
        if(isFinite(velocity))
            find().walk(velocity);
        else if(m_physics)
            m_physics->warnAboutPush(m_entity);
    }

    void GameCharacter::jump(float speed)
    {
        if(std::isfinite(speed))
            find().jump(speed);
        else if(m_physics)
            m_physics->warnAboutPush(m_entity);
    }

    bool GameCharacter::isOnGround() const
    {
        return find().isOnGround();
    }

    math::Vec3 GameCharacter::getVelocity() const
    {
        return find().getVelocity();
    }

    physics::Character GameCharacter::find() const
    {
        return m_physics && m_physics->m_runner ? m_physics->m_runner->findCharacter(m_entity) : physics::Character();
    }

    GameBody GamePhysics::findBody(Entity entity)
    {
        return entity.isValid() ? GameBody(*this, PhysicsRunner::findBodyEntity(entity)) : GameBody();
    }

    GameCharacter GamePhysics::findCharacter(Entity entity)
    {
        return entity.isValid() ? GameCharacter(*this, PhysicsRunner::findBodyEntity(entity)) : GameCharacter();
    }

    std::optional<RayHit> GamePhysics::raycast(const Ray& ray)
    {
        if(!isFinite(ray.from) || !isFinite(ray.direction) || ray.direction == math::Vec3(0.0f) || std::isnan(ray.distance) || std::isnan(ray.radius))
        {
            warnAboutSearch();
            return {};
        }

        Ray limited = ray;
        limited.distance = std::min(ray.distance, k_maxDistance);
        limited.radius = std::min(ray.radius, k_maxDistance);
        return m_runner ? m_runner->raycast(limited) : std::nullopt;
    }

    std::vector<Entity> GamePhysics::findInSphere(const math::Vec3& center, float radius, Entity ignore)
    {
        if(!isFinite(center) || std::isnan(radius))
        {
            warnAboutSearch();
            return {};
        }

        return m_runner ? m_runner->findInSphere(center, std::min(radius, k_maxDistance), ignore) : std::vector<Entity>();
    }

    void GamePhysics::start(PhysicsRunner& runner)
    {
        m_runner = &runner;
        m_hasWarnedAboutPush = false;
        m_hasWarnedAboutSearch = false;
    }

    void GamePhysics::warnAboutPush(Entity entity)
    {
        if(!std::exchange(m_hasWarnedAboutPush, true))
            VLX_WARN("A script pushed or moved {} with a value that is not a number, so nothing happened. This comes for example from normalize() of a direction without a length", getNameForLog(entity));
    }

    void GamePhysics::warnAboutSearch()
    {
        if(!std::exchange(m_hasWarnedAboutSearch, true))
            VLX_WARN("A script sent a ray without a direction or searched with a value that is not a number, so it found nothing. This comes for example from normalize() of a direction without a length");
    }
} //namespace vlx::engine
