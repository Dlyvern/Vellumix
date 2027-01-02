#include "touch_tracker.hpp"

#include "jolt_math.hpp"
#include "jolt_shape.hpp"
#include "world_impl.hpp"

#include <algorithm>
#include <utility>

namespace vlx::physics
{
    TouchTracker::TouchTracker(const JPH::PhysicsSystem& system) : m_system(system)
    {

    }

    void TouchTracker::beginStep(World& world, float substepTime)
    {
        for(const TouchId id : m_ended)
            m_entries.remove(id);

        m_started.clear();
        m_ended.clear();
        m_world = &world;
        m_substepTime = substepTime;

        if(!std::exchange(m_hasLostBody, false))
            return;

        m_entries.forEachWithHandle([this](TouchId id, const Entry& entry)
        {
            if(!find(entry.parts.GetBody1ID()) || !find(entry.parts.GetBody2ID()))
                end(id);
        });
    }

    void TouchTracker::finishStep()
    {
        std::ranges::stable_sort(m_contacts, [](const Contact& first, const Contact& second) { return first.parts < second.parts; });

        for(const Contact& contact : m_contacts)
            take(contact);

        m_contacts.clear();
        endLeftInSleep();
    }

    void TouchTracker::noticeDestroyedBody()
    {
        m_hasLostBody = true;
    }

    TouchId TouchTracker::startForCharacter(Touch touch, const JPH::BodyID& character, const JPH::BodyID& other)
    {
        Entry entry;
        entry.parts = {character, JPH::SubShapeID(), other, JPH::SubShapeID()};
        entry.isFromCharacter = true;

        touch.id = m_entries.add(entry);
        m_started.push_back(touch);
        return touch.id;
    }

    bool TouchTracker::isTouching(TouchId id) const
    {
        const Entry* entry = m_entries.get(id);
        return entry && !entry->hasEnded;
    }

    void TouchTracker::end(TouchId id)
    {
        Entry& entry = *m_entries.get(id);
        entry.isAsleep = false;
        entry.hasEnded = true;
        m_ended.push_back(id);

        if(!entry.isFromCharacter)
            m_ids.erase(entry.parts);
    }

    std::span<const Touch> TouchTracker::getStarted() const
    {
        return m_started;
    }

    std::span<const TouchId> TouchTracker::getEnded() const
    {
        return m_ended;
    }

    void TouchTracker::OnContactAdded(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold, JPH::ContactSettings&)
    {
        if(first.IsSensor() && second.IsSensor())
            return;

        const Contact contact = describe(first, second, manifold);
        const std::scoped_lock lock(m_mutex);

        if(contact.state == State::Near)
        {
            m_near.insert(contact.parts);
            m_nearCount = m_near.size();
        }

        m_contacts.push_back(contact);
    }

    void TouchTracker::OnContactPersisted(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold, JPH::ContactSettings&)
    {
        if(m_nearCount == 0 || first.IsSensor() || second.IsSensor())
            return;

        const Contact contact = describe(first, second, manifold);

        if(contact.state == State::Near)
            return;

        const std::scoped_lock lock(m_mutex);

        if(m_near.erase(contact.parts) == 0)
            return;

        m_nearCount = m_near.size();
        m_contacts.push_back(contact);
    }

    void TouchTracker::OnContactRemoved(const JPH::SubShapeIDPair& parts)
    {
        const State state = isAwake(parts) ? State::Gone : State::Asleep;
        const std::scoped_lock lock(m_mutex);

        if(m_near.erase(parts) > 0)
            m_nearCount = m_near.size();

        m_contacts.push_back({parts, state, {}});
    }

    TouchTracker::Contact TouchTracker::describe(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold) const
    {
        constexpr float k_touchGap = 0.001f;

        const World::Impl& world = *m_world->m_impl;
        const JPH::uint count = manifold.mRelativeContactPointsOn1.size();
        JPH::Vec3 firstPoint = JPH::Vec3::sZero();
        JPH::Vec3 secondPoint = JPH::Vec3::sZero();
        float speed = 0.0f;

        for(JPH::uint i = 0; i < count; ++i)
        {
            const JPH::Vec3 onFirst = manifold.GetWorldSpaceContactPointOn1(i);
            const JPH::Vec3 onSecond = manifold.GetWorldSpaceContactPointOn2(i);
            firstPoint += onFirst / float(count);
            secondPoint += onSecond / float(count);
            speed = std::max(speed, (world.getPointVelocity(first, onFirst) - world.getPointVelocity(second, onSecond)).Dot(manifold.mWorldSpaceNormal));
        }

        const bool isTrigger = first.IsSensor() || second.IsSensor();
        const float gap = -manifold.mPenetrationDepth;
        const bool isTouching = isTrigger || gap <= k_touchGap + speed * m_substepTime;

        Contact contact;
        contact.parts = {first.GetID(), manifold.mSubShapeID1, second.GetID(), manifold.mSubShapeID2};
        contact.state = isTouching ? State::Touching : State::Near;
        contact.touch.first = World::Impl::getHandle(*m_world, first);
        contact.touch.second = World::Impl::getHandle(*m_world, second);
        contact.touch.firstShape = getShapeIndex(first, manifold.mSubShapeID1);
        contact.touch.secondShape = getShapeIndex(second, manifold.mSubShapeID2);
        contact.touch.firstPoint = fromJolt(firstPoint);
        contact.touch.secondPoint = fromJolt(secondPoint);
        contact.touch.normal = fromJolt(manifold.mWorldSpaceNormal);
        contact.touch.speed = speed;
        contact.touch.isTrigger = isTrigger;
        return contact;
    }

    const JPH::Body* TouchTracker::find(const JPH::BodyID& id) const
    {
        return m_system.GetBodyLockInterfaceNoLock().TryGetBody(id);
    }

    bool TouchTracker::isAwake(const JPH::SubShapeIDPair& parts) const
    {
        const JPH::Body* first = find(parts.GetBody1ID());
        const JPH::Body* second = find(parts.GetBody2ID());
        return (first && first->IsActive()) || (second && second->IsActive());
    }

    void TouchTracker::take(const Contact& contact)
    {
        const auto known = m_ids.find(contact.parts);

        if(known == m_ids.end())
        {
            if(contact.state == State::Touching)
                start(contact);

            return;
        }

        const TouchId id = known->second;

        if(contact.state == State::Gone)
        {
            end(id);
            return;
        }

        Entry& entry = *m_entries.get(id);
        entry.isAsleep = contact.state == State::Asleep;
        entry.wasAwake = false;

        if(entry.isAsleep)
            m_asleep.push_back(id);
    }

    void TouchTracker::start(const Contact& contact)
    {
        Touch touch = contact.touch;
        touch.id = m_entries.add({contact.parts});
        m_ids.emplace(contact.parts, touch.id);
        m_started.push_back(touch);
    }

    void TouchTracker::endLeftInSleep()
    {
        std::erase_if(m_asleep, [this](TouchId id)
        {
            Entry* entry = m_entries.get(id);

            if(!entry || !entry->isAsleep)
                return true;

            const bool isStillAwake = isAwake(entry->parts);
            const bool wasAwake = std::exchange(entry->wasAwake, isStillAwake);

            if(!isStillAwake || !wasAwake)
                return false;

            end(id);
            return true;
        });
    }
} //namespace vlx::physics
