#ifndef VLX_ENGINE_COMPONENTS_FOG_HPP
#define VLX_ENGINE_COMPONENTS_FOG_HPP

#include "vellumix/math/math.hpp"

namespace vlx::engine::components
{
    struct Fog
    {
        math::Vec3 color{1.0f};
        float density{0.02f};
        float height{0.0f};
        float fade{10.0f};
        float sunGlow{0.5f};

        bool operator==(const Fog&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_FOG_HPP
