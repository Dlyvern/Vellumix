#ifndef VLX_ENGINE_SUN_PROJECTION_HPP
#define VLX_ENGINE_SUN_PROJECTION_HPP

#include "vellumix/math/frustum.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>

namespace vlx::engine
{
    math::Vec3 getUpFor(const math::Vec3& direction);
    math::Vec3 getSunPosition(const math::Vec3& sunDirection);
    math::Mat4 makeSunMatrix(const math::Vec3& center, float radius, const math::Vec3& sunDirection, uint32_t resolution, float extraRange);
    math::Frustum makeSunFrustum(const math::Mat4& sunMatrix);
    math::Frustum makeCasterFrustum(const math::Frustum& receivers, const math::Vec3& sunDirection, float padding);
} //namespace vlx::engine

#endif //VLX_ENGINE_SUN_PROJECTION_HPP
