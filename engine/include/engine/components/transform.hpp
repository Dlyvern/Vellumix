#ifndef VLX_ENGINE_COMPONENTS_TRANSFORM_HPP
#define VLX_ENGINE_COMPONENTS_TRANSFORM_HPP

#include "vellumix/math/math.hpp"

namespace vlx::engine::components
{
    struct Transform
    {
        math::Vec3 position{0.0f};
        math::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        math::Vec3 scale{1.0f};

        // translate * rotate * scale
        math::Mat4 matrix() const;
        static Transform fromMatrix(const math::Mat4& matrix);

        bool operator==(const Transform&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_TRANSFORM_HPP