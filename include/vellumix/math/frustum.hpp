#ifndef VLX_MATH_FRUSTRUM_HPP
#define VLX_MATH_FRUSTRUM_HPP

#include "math.hpp"
#include "aabb.hpp"

#include <array>
#include <cmath>

namespace vlx::math
{
    struct Plane
    {
        Vec3 normal{0.0f};
        float distance{0.0f};
    };

    struct Frustum
    {
        std::array<Plane, 6> planes;
    };

    inline Frustum makeFrustum(const Mat4& viewProjection)
    {
        Frustum frustum;

        auto makePlane = [](float a, float b, float c, float d) -> Plane
        {
            const float length = std::sqrt(
                a * a +
                b * b +
                c * c
            );

            const float invLength = 1.0f / length;

            return Plane{
                Vec3(
                    a * invLength,
                    b * invLength,
                    c * invLength
                ),
                d * invLength
            };
        };

        // Left
        frustum.planes[0] = makePlane(
            viewProjection[0][3] + viewProjection[0][0],
            viewProjection[1][3] + viewProjection[1][0],
            viewProjection[2][3] + viewProjection[2][0],
            viewProjection[3][3] + viewProjection[3][0]
        );

        // Right
        frustum.planes[1] = makePlane(
            viewProjection[0][3] - viewProjection[0][0],
            viewProjection[1][3] - viewProjection[1][0],
            viewProjection[2][3] - viewProjection[2][0],
            viewProjection[3][3] - viewProjection[3][0]
        );

        // Bottom
        frustum.planes[2] = makePlane(
            viewProjection[0][3] + viewProjection[0][1],
            viewProjection[1][3] + viewProjection[1][1],
            viewProjection[2][3] + viewProjection[2][1],
            viewProjection[3][3] + viewProjection[3][1]
        );

        // Top
        frustum.planes[3] = makePlane(
            viewProjection[0][3] - viewProjection[0][1],
            viewProjection[1][3] - viewProjection[1][1],
            viewProjection[2][3] - viewProjection[2][1],
            viewProjection[3][3] - viewProjection[3][1]
        );

        // Near (Vulkan: ZO clip space)
        frustum.planes[4] = makePlane(
            viewProjection[0][2],
            viewProjection[1][2],
            viewProjection[2][2],
            viewProjection[3][2]
        );

        // Far
        frustum.planes[5] = makePlane(
            viewProjection[0][3] - viewProjection[0][2],
            viewProjection[1][3] - viewProjection[1][2],
            viewProjection[2][3] - viewProjection[2][2],
            viewProjection[3][3] - viewProjection[3][2]
        );

        return frustum;
    }

    inline bool intersects(const Frustum& frustum, const AABB& box)
    {
        for (const Plane& plane : frustum.planes)
        {
            const Vec3 positiveVertex{
                plane.normal.x >= 0.0f ? box.max.x : box.min.x,
                plane.normal.y >= 0.0f ? box.max.y : box.min.y,
                plane.normal.z >= 0.0f ? box.max.z : box.min.z
            };

            const float distance =
                dot(plane.normal, positiveVertex) + plane.distance;

            if (distance < 0.0f)
                return false;
        }

        return true;
    }

} //namespace vlx::math

#endif //VLX_MATH_FRUSTRUM_HPP