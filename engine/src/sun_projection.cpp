#include "sun_projection.hpp"

#include <cmath>

namespace vlx::engine
{
    math::Vec3 getUpFor(const math::Vec3& direction)
    {
        return std::abs(direction.y) > 0.99f ? math::Vec3(0.0f, 0.0f, 1.0f) : math::Vec3(0.0f, 1.0f, 0.0f);
    }

    math::Vec3 getSunPosition(const math::Vec3& sunDirection)
    {
        constexpr float k_farAway = 1e7f;
        return sunDirection * k_farAway;
    }

    math::Mat4 makeSunMatrix(const math::Vec3& center, float radius, const math::Vec3& sunDirection, uint32_t resolution, float extraRange)
    {
        const float texelsPerUnit = static_cast<float>(resolution) * 0.5f;
        const math::Mat4 view = math::lookAt(center + sunDirection * radius, center, getUpFor(sunDirection));
        math::Mat4 projection = math::ortho(-radius, radius, -radius, radius, -extraRange, radius * 2.0f);

        const math::Vec4 origin = projection * view * math::Vec4(0.0f, 0.0f, 0.0f, 1.0f);
        projection[3][0] += std::round(origin.x * texelsPerUnit) / texelsPerUnit - origin.x;
        projection[3][1] += std::round(origin.y * texelsPerUnit) / texelsPerUnit - origin.y;

        return projection * view;
    }

    math::Frustum makeSunFrustum(const math::Mat4& sunMatrix)
    {
        math::Frustum frustum = math::makeFrustum(sunMatrix);
        frustum.planes[4] = {math::Vec3(0.0f), 1.0f};
        return frustum;
    }

    math::Frustum makeCasterFrustum(const math::Frustum& receivers, const math::Vec3& sunDirection, float padding)
    {
        math::Frustum frustum = receivers;

        for(math::Plane& plane : frustum.planes)
        {
            if(math::dot(plane.normal, sunDirection) < 0.0f)
                plane = {math::Vec3(0.0f), 1.0f};
            else
                plane.distance += padding;
        }

        return frustum;
    }
} //namespace vlx::engine
