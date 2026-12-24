#ifndef VLX_MATH_AABB_HPP
#define VLX_MATH_AABB_HPP

#include "math.hpp"

#include <cmath>

namespace vlx::math
{
    struct AABB
    {
        Vec3 min{0.0f};
        Vec3 max{0.0f};
    };

    inline Vec3 center(const AABB& box)
    {
        return (box.min + box.max) * 0.5f;
    }

    inline Vec3 extents(const AABB& box)
    {
        return (box.max - box.min) * 0.5f;
    }

    inline AABB transform(const AABB& box, const Mat4& m)
    {
        const Vec3 c = center(box);
        const Vec3 e = extents(box);

        // Transform center as a point.
        const Vec3 transformedCenter = Vec3(
            m[0][0] * c.x + m[1][0] * c.y + m[2][0] * c.z + m[3][0],
            m[0][1] * c.x + m[1][1] * c.y + m[2][1] * c.z + m[3][1],
            m[0][2] * c.x + m[1][2] * c.y + m[2][2] * c.z + m[3][2]
        );

        // Transform extents using the absolute linear matrix.
        const Vec3 transformedExtents = Vec3(
            std::abs(m[0][0]) * e.x + std::abs(m[1][0]) * e.y + std::abs(m[2][0]) * e.z,
            std::abs(m[0][1]) * e.x + std::abs(m[1][1]) * e.y + std::abs(m[2][1]) * e.z,
            std::abs(m[0][2]) * e.x + std::abs(m[1][2]) * e.y + std::abs(m[2][2]) * e.z
        );

        return AABB{transformedCenter - transformedExtents,
            transformedCenter + transformedExtents};
    }

} //namespace vlx::math

#endif //VLX_MATH_AABB_HPP