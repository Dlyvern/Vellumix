#ifndef VLX_PHYSICS_TOUCH_HPP
#define VLX_PHYSICS_TOUCH_HPP

#include "vellumix/physics/body.hpp"

#include "vellumix/core/handle.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>

namespace vlx::physics
{
    using TouchId = core::Handle<struct TouchTag>;

    struct Touch
    {
        TouchId id;
        Body first;
        Body second;
        uint32_t firstShape{0};
        uint32_t secondShape{0};
        math::Vec3 firstPoint{0.0f};
        math::Vec3 secondPoint{0.0f};
        math::Vec3 normal{0.0f};
        float speed{0.0f};
        bool isTrigger{false};
    };
} //namespace vlx::physics

#endif //VLX_PHYSICS_TOUCH_HPP
