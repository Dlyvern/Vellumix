#ifndef VLX_ENGINE_COMPONENTS_SKY_HPP
#define VLX_ENGINE_COMPONENTS_SKY_HPP

#include "vellumix/math/math.hpp"

namespace vlx::engine::components
{
    struct Sky
    {
        float haze{1.0f};
        math::Vec3 groundColor{0.25f};
        float sunDiskSize{0.545f};
        float cloudCoverage{0.4f};
        float cloudDensity{1.0f};
        float cloudAltitude{1500.0f};
        float highClouds{0.35f};
        float windDirection{30.0f};
        float windSpeed{12.0f};

        bool operator==(const Sky&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_SKY_HPP
