#ifndef VLX_PHYSICS_JOLT_SHAPE_HPP
#define VLX_PHYSICS_JOLT_SHAPE_HPP

#include "vellumix/physics/shape.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <cstdint>
#include <span>

namespace vlx::physics
{
    struct Surface
    {
        float friction{0.0f};
        float restitution{0.0f};
    };

    JPH::Ref<JPH::Shape> createJoltGeometry(const Shape& shape);
    JPH::ShapeRefC createJoltShape(std::span<const Shape> shapes);

    uint32_t getShapeIndex(const JPH::Body& body, const JPH::SubShapeID& part);
    Surface getSurface(const JPH::Body& body, const JPH::SubShapeID& part);
} //namespace vlx::physics

#endif //VLX_PHYSICS_JOLT_SHAPE_HPP
