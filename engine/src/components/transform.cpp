#include "engine/components/transform.hpp"

namespace vlx::engine::components
{
    math::Mat4 Transform::matrix() const
    {
        return math::translate(math::identity(), position)
             * math::toMat4(rotation)
             * math::scale(math::identity(), scale);
    }
} //namespace vlx::engine::components
