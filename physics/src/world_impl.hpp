#ifndef VLX_PHYSICS_WORLD_IMPL_HPP
#define VLX_PHYSICS_WORLD_IMPL_HPP

#include "collision_layers.hpp"

#include "vellumix/physics/world.hpp"

#include "vellumix/core/pool.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <cstdint>
#include <vector>

namespace vlx::physics
{
    struct World::Impl
    {
        struct BodySlot
        {
            JPH::Body* body{nullptr};
            uint64_t movedInStep{0};
        };

        explicit Impl(const WorldDesc& desc);

        static JPH::Body* find(const Body& body);
        static JPH::Body* findDynamic(const Body& body);

        void wake(const JPH::Body& body);
        void wakeTouching(const JPH::Body& body);
        void destroy(BodyId id);

        void addNewBodies();
        void collectMovedBodies(World& world);

        LayerTrees layerTrees;
        LayerPairFilter layerPairFilter;
        LayerTreeFilter layerTreeFilter;
        JPH::TempAllocatorImplWithMallocFallback stepMemory;
        JPH::JobSystemThreadPool jobs;
        JPH::PhysicsSystem system;

        core::Pool<BodySlot, BodyId> bodies;
        std::vector<BodyId> newBodies;
        std::vector<Body> movedBodies;
        uint32_t substeps{1};
        uint64_t stepCount{0};
        bool isFull{false};
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_WORLD_IMPL_HPP
