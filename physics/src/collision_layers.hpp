#ifndef VLX_PHYSICS_COLLISION_LAYERS_HPP
#define VLX_PHYSICS_COLLISION_LAYERS_HPP

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

namespace vlx::physics
{
    inline constexpr JPH::ObjectLayer k_staticLayer = 0;
    inline constexpr JPH::ObjectLayer k_movingLayer = 1;

    inline constexpr JPH::BroadPhaseLayer k_staticTree(0);
    inline constexpr JPH::BroadPhaseLayer k_movingTree(1);

    class LayerTrees final : public JPH::BroadPhaseLayerInterface
    {
    public:
        JPH::uint GetNumBroadPhaseLayers() const override
        {
            return 2;
        }

        JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override
        {
            return layer == k_staticLayer ? k_staticTree : k_movingTree;
        }
    };

    class LayerPairFilter final : public JPH::ObjectLayerPairFilter
    {
    public:
        bool ShouldCollide(JPH::ObjectLayer first, JPH::ObjectLayer second) const override
        {
            return first == k_movingLayer || second == k_movingLayer;
        }
    };

    class LayerTreeFilter final : public JPH::ObjectVsBroadPhaseLayerFilter
    {
    public:
        bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer tree) const override
        {
            return layer == k_movingLayer || tree == k_movingTree;
        }
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_COLLISION_LAYERS_HPP
