#ifndef VLX_ENGINE_COLLISION_HPP
#define VLX_ENGINE_COLLISION_HPP

#include "engine/entity.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::engine
{
    struct Collision
    {
        Entity entity;
        Entity part;
        math::Vec3 point{0.0f};
        math::Vec3 normal{0.0f};
        float speed{0.0f};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_COLLISION_HPP
