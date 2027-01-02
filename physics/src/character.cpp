#include "vellumix/physics/character.hpp"

#include "character_mover.hpp"
#include "jolt_math.hpp"
#include "world_impl.hpp"

namespace vlx::physics
{
    Character::Character(World* world, CharacterId id) : m_world(world), m_id(id)
    {

    }

    bool Character::isValid() const
    {
        return World::Impl::find(*this) != nullptr;
    }

    CharacterId Character::getId() const
    {
        return m_id;
    }

    Body Character::getBody() const
    {
        const CharacterMover* mover = World::Impl::find(*this);
        return mover ? World::Impl::getHandle(*m_world, mover->getBody()) : Body();
    }

    void Character::walk(const math::Vec3& velocity)
    {
        if(CharacterMover* mover = World::Impl::find(*this))
            mover->walk(toJolt(velocity));
    }

    void Character::jump(float speed)
    {
        if(CharacterMover* mover = World::Impl::find(*this))
            mover->jump(speed);
    }

    bool Character::isOnGround() const
    {
        const CharacterMover* mover = World::Impl::find(*this);
        return mover && mover->isOnGround();
    }

    math::Vec3 Character::getWalkVelocity() const
    {
        const CharacterMover* mover = World::Impl::find(*this);
        return mover ? fromJolt(mover->getWalkVelocity()) : math::Vec3(0.0f);
    }

    math::Vec3 Character::getVelocity() const
    {
        const CharacterMover* mover = World::Impl::find(*this);
        return mover ? fromJolt(mover->getVelocity()) : math::Vec3(0.0f);
    }

    math::Vec3 Character::getPosition() const
    {
        const CharacterMover* mover = World::Impl::find(*this);
        return mover ? fromJolt(mover->getPosition()) : math::Vec3(0.0f);
    }

    void Character::setPosition(const math::Vec3& position)
    {
        if(CharacterMover* mover = World::Impl::find(*this))
        {
            mover->setPosition(toJolt(position));
            m_world->m_impl->placeBody(*mover);
        }
    }

    void Character::setRotation(const math::Quat& rotation)
    {
        if(CharacterMover* mover = World::Impl::find(*this))
        {
            mover->setRotation(toJolt(rotation));
            m_world->m_impl->placeBody(*mover);
        }
    }

    void Character::destroy()
    {
        getBody().destroy();
    }
} //namespace vlx::physics
