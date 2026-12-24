#ifndef VLX_ENGINE_COMPONENTS_LIGHT_HPP
#define VLX_ENGINE_COMPONENTS_LIGHT_HPP

#include "vellumix/math/math.hpp"

namespace vlx::engine::components
{
    struct DirectionalLight
    {
        math::Vec3 color{1.0f};
        float illuminance{100000.0f};
        bool castShadow{true};

        bool operator==(const DirectionalLight&) const = default;
    };

    struct PointLight
    {
        math::Vec3 color{1.0f};
        float intensity{64.0f};
        float range{10.0f};
        bool castShadow{false};

        bool operator==(const PointLight&) const = default;
    };

    struct SpotLight
    {
        math::Vec3 color{1.0f};
        float intensity{64.0f};
        float range{10.0f};
        float innerConeAngle{math::radians(20.0f)};
        float outerConeAngle{math::radians(30.0f)};
        bool castShadow{false};

        bool operator==(const SpotLight&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_LIGHT_HPP
