#ifndef VLX_ENGINE_RAY_HPP
#define VLX_ENGINE_RAY_HPP

#include "engine/entity.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::engine
{
    struct Ray
    {
        math::Vec3 from{0.0f};
        math::Vec3 direction{0.0f, 0.0f, -1.0f};
        float distance{1000.0f};
        float radius{0.0f};
        Entity ignore;
    };

    struct RayHit
    {
        Entity entity;
        Entity part;
        math::Vec3 point{0.0f};
        math::Vec3 normal{0.0f};
        float distance{0.0f};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_RAY_HPP
