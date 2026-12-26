#ifndef VLX_PHYSICS_JOLT_MATH_HPP
#define VLX_PHYSICS_JOLT_MATH_HPP

#include "vellumix/math/math.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Vec3.h>

namespace vlx::physics
{
    inline JPH::Vec3 toJolt(const math::Vec3& value)
    {
        return {value.x, value.y, value.z};
    }

    inline JPH::Quat toJolt(const math::Quat& value)
    {
        return JPH::Quat(value.x, value.y, value.z, value.w).Normalized();
    }

    inline math::Vec3 fromJolt(JPH::Vec3Arg value)
    {
        return {value.GetX(), value.GetY(), value.GetZ()};
    }

    inline math::Quat fromJolt(JPH::QuatArg value)
    {
        return math::Quat(value.GetW(), value.GetX(), value.GetY(), value.GetZ());
    }
} //namespace vlx::physics

#endif //VLX_PHYSICS_JOLT_MATH_HPP
