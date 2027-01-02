#ifndef VLX_PHYSICS_TOUCH_TRACKER_HPP
#define VLX_PHYSICS_TOUCH_TRACKER_HPP

#include "vellumix/physics/touch.hpp"
#include "vellumix/physics/world.hpp"

#include "vellumix/core/pool.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vlx::physics
{
    class TouchTracker final : public JPH::ContactListener
    {
    public:
        explicit TouchTracker(const JPH::PhysicsSystem& system);

        void beginStep(World& world, float substepTime);
        void finishStep();
        void noticeDestroyedBody();

        TouchId startForCharacter(Touch touch, const JPH::BodyID& character, const JPH::BodyID& other);
        bool isTouching(TouchId id) const;
        void end(TouchId id);

        std::span<const Touch> getStarted() const;
        std::span<const TouchId> getEnded() const;

        void OnContactAdded(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings) override;
        void OnContactPersisted(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings) override;
        void OnContactRemoved(const JPH::SubShapeIDPair& parts) override;

    private:
        enum class State
        {
            Near,
            Touching,
            Asleep,
            Gone
        };

        struct Contact
        {
            JPH::SubShapeIDPair parts;
            State state{State::Gone};
            Touch touch;
        };

        struct Entry
        {
            JPH::SubShapeIDPair parts;
            bool isFromCharacter{false};
            bool isAsleep{false};
            bool wasAwake{false};
            bool hasEnded{false};
        };

        Contact describe(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold) const;
        const JPH::Body* find(const JPH::BodyID& id) const;
        bool isAwake(const JPH::SubShapeIDPair& parts) const;

        void take(const Contact& contact);
        void start(const Contact& contact);
        void endLeftInSleep();

        const JPH::PhysicsSystem& m_system;
        World* m_world{nullptr};
        float m_substepTime{0.0f};
        bool m_hasLostBody{false};

        std::mutex m_mutex;
        std::vector<Contact> m_contacts;
        std::unordered_set<JPH::SubShapeIDPair> m_near;
        std::atomic<size_t> m_nearCount{0};

        core::Pool<Entry, TouchId> m_entries;
        std::unordered_map<JPH::SubShapeIDPair, TouchId> m_ids;
        std::vector<TouchId> m_asleep;
        std::vector<Touch> m_started;
        std::vector<TouchId> m_ended;
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_TOUCH_TRACKER_HPP
