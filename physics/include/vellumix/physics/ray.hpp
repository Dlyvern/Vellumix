#ifndef VLX_PHYSICS_RAY_HPP
#define VLX_PHYSICS_RAY_HPP

#include "vellumix/physics/body.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <functional>

namespace vlx::physics
{
    struct Ray
    {
        math::Vec3 from{0.0f};
        math::Vec3 direction{0.0f, 0.0f, -1.0f};
        float distance{1000.0f};
        float radius{0.0f};
    };

    struct RayHit
    {
        Body body;
        uint32_t shape{0};
        math::Vec3 point{0.0f};
        math::Vec3 normal{0.0f};
        float distance{0.0f};
    };

    using BodyFilter = std::function<bool(const Body& body)>;
} //namespace vlx::physics

#endif //VLX_PHYSICS_RAY_HPP
