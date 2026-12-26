#ifndef VLX_PHYSICS_SHAPE_HPP
#define VLX_PHYSICS_SHAPE_HPP

#include "vellumix/math/math.hpp"

#include <variant>

namespace vlx::physics
{
    struct Box
    {
        math::Vec3 size{1.0f};

        bool operator==(const Box&) const = default;
    };

    struct Sphere
    {
        float radius{0.5f};

        bool operator==(const Sphere&) const = default;
    };

    struct Capsule
    {
        float radius{0.5f};
        float height{2.0f};

        bool operator==(const Capsule&) const = default;
    };

    struct Shape
    {
        std::variant<Box, Sphere, Capsule> geometry;
        math::Vec3 position{0.0f};
        math::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        float friction{0.5f};
        float restitution{0.0f};

        bool operator==(const Shape&) const = default;
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_SHAPE_HPP
