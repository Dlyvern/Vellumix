#ifndef VLX_PHYSICS_WORLD_IMPL_HPP
#define VLX_PHYSICS_WORLD_IMPL_HPP

#include "character_mover.hpp"
#include "collision_layers.hpp"
#include "touch_tracker.hpp"

#include "vellumix/physics/world.hpp"

#include "vellumix/core/pool.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace vlx::physics
{
    struct World::Impl
    {
        struct BodySlot
        {
            JPH::Body* body{nullptr};
            uint64_t movedInStep{0};
            CharacterId character;
        };

        class QueryFilter;

        explicit Impl(const WorldDesc& desc);

        static JPH::Body* find(const Body& body);
        static JPH::Body* findDynamic(const Body& body);
        static CharacterMover* find(const Character& character);
        static BodyId getId(const JPH::Body& body);
        static Body getHandle(World& world, const JPH::Body& body);
        JPH::Vec3 getPointVelocity(const JPH::Body& body, JPH::Vec3Arg point) const;

        void wake(const JPH::Body& body);
        void wakeTouching(const JPH::Body& body);
        void destroy(BodyId id);

        void addNewBodies();
        void collectMovedBodies(World& world);
        void moveCharacters(float deltaTime);
        void placeBody(const CharacterMover& mover);

        LayerTrees layerTrees;
        LayerPairFilter layerPairFilter;
        LayerTreeFilter layerTreeFilter;
        JPH::TempAllocatorImplWithMallocFallback stepMemory;
        JPH::JobSystemThreadPool jobs;
        JPH::PhysicsSystem system;
        TouchTracker touches{system};

        core::Pool<BodySlot, BodyId> bodies;
        core::Pool<std::unique_ptr<CharacterMover>, CharacterId> characters;
        std::vector<BodyId> newBodies;
        std::vector<Body> movedBodies;
        uint32_t substeps{1};
        uint64_t stepCount{0};
        bool isFull{false};
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_WORLD_IMPL_HPP
