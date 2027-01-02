#include "jolt_shape.hpp"

#include "jolt_math.hpp"

#include "vellumix/core/log.hpp"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CompoundShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <variant>

namespace vlx::physics
{
    namespace
    {
        constexpr float k_maxRoundedPart = 0.2f;
    } //namespace

    JPH::Ref<JPH::Shape> createJoltGeometry(const Shape& shape)
    {
        if(const Box* box = std::get_if<Box>(&shape.geometry))
        {
            const math::Vec3 half = box->size * 0.5f;

            if(!(half.x > 0.0f && half.y > 0.0f && half.z > 0.0f))
            {
                VLX_ERROR("A box needs a size above 0, got {} x {} x {}", box->size.x, box->size.y, box->size.z);
                return nullptr;
            }

            const float rounding = std::min(JPH::cDefaultConvexRadius, std::min({half.x, half.y, half.z}) * k_maxRoundedPart);
            return new JPH::BoxShape(toJolt(half), rounding);
        }

        if(const Sphere* sphere = std::get_if<Sphere>(&shape.geometry))
        {
            if(!(sphere->radius > 0.0f))
            {
                VLX_ERROR("A sphere needs a radius above 0, got {}", sphere->radius);
                return nullptr;
            }

            return new JPH::SphereShape(sphere->radius);
        }

        const Capsule& capsule = std::get<Capsule>(shape.geometry);

        if(!(capsule.radius > 0.0f))
        {
            VLX_ERROR("A capsule needs a radius above 0, got {}", capsule.radius);
            return nullptr;
        }

        const float halfCylinder = capsule.height * 0.5f - capsule.radius;

        if(!(halfCylinder > 0.0f))
            return new JPH::SphereShape(capsule.radius);

        return new JPH::CapsuleShape(halfCylinder, capsule.radius);
    }

    JPH::ShapeRefC createJoltShape(std::span<const Shape> shapes)
    {
        if(shapes.empty())
        {
            VLX_ERROR("A body needs at least one shape");
            return nullptr;
        }

        const auto createPart = [](const Shape& shape)
        {
            const JPH::Ref<JPH::Shape> geometry = createJoltGeometry(shape);

            if(geometry)
                geometry->SetUserData(std::bit_cast<uint64_t>(Surface{shape.friction, shape.restitution}));

            return geometry;
        };

        if(shapes.size() == 1)
        {
            const Shape& shape = shapes.front();
            const JPH::Ref<JPH::Shape> geometry = createPart(shape);
            const bool isCentered = shape.position == math::Vec3(0.0f) && shape.rotation == Shape{}.rotation;

            if(!geometry || isCentered)
                return geometry.GetPtr();

            return new JPH::RotatedTranslatedShape(toJolt(shape.position), toJolt(shape.rotation), geometry);
        }

        JPH::StaticCompoundShapeSettings settings;
        settings.SetEmbedded();

        for(const Shape& shape : shapes)
        {
            const JPH::Ref<JPH::Shape> geometry = createPart(shape);

            if(!geometry)
                return nullptr;

            settings.AddShape(toJolt(shape.position), toJolt(shape.rotation), geometry);
        }

        const JPH::Shape::ShapeResult result = settings.Create();

        if(result.HasError())
        {
            VLX_ERROR("Failed to combine {} shapes: {}", shapes.size(), result.GetError().c_str());
            return nullptr;
        }

        return result.Get();
    }

    uint32_t getShapeIndex(const JPH::Body& body, const JPH::SubShapeID& part)
    {
        const JPH::Shape& shape = *body.GetShape();

        if(shape.GetType() != JPH::EShapeType::Compound)
            return 0;

        JPH::SubShapeID rest;
        return static_cast<const JPH::CompoundShape&>(shape).GetSubShapeIndexFromID(part, rest);
    }

    Surface getSurface(const JPH::Body& body, const JPH::SubShapeID& part)
    {
        return std::bit_cast<Surface>(uint64_t(body.GetShape()->GetSubShapeUserData(part)));
    }
} //namespace vlx::physics
