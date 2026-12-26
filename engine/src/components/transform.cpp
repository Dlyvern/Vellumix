#include "engine/components/transform.hpp"

namespace vlx::engine::components
{
    math::Mat4 Transform::matrix() const
    {
        return math::translate(math::identity(), position)
             * math::toMat4(rotation)
             * math::scale(math::identity(), scale);
    }

    Transform Transform::fromMatrix(const math::Mat4& matrix)
    {
        math::Mat3 axes(matrix);

        Transform transform;
        transform.position = math::Vec3(matrix[3]);
        transform.scale = math::Vec3(math::length(axes[0]), math::length(axes[1]), math::length(axes[2]));

        const float determinant = math::determinant(axes);

        if(determinant == 0.0f)
            return transform;

        if(determinant < 0.0f)
            transform.scale.x = -transform.scale.x;

        for(int axis = 0; axis < 3; ++axis)
            axes[axis] /= transform.scale[axis];

        transform.rotation = math::normalize(math::toQuat(axes));
        return transform;
    }
} //namespace vlx::engine::components
